/*
 * 2026 Hvate
 * All rights reserved.
 *
 * trade_server_recovery.cpp — Ts 订单流水与重启接管：
 * 打开流水续编单号 → 挂单快照到达后核对未完结订单 → 仍在挂的接管 → 策略按名字认领。
 */
#include "trade_server_t.h"
#include "trade_server_internal.h"

#include "ploutus/log/logger_t.h"
#include "ploutus/time/calendar_time_t.h"
#include "ploutus/interface/order_owner_name_i.h"

#include <cmath>
#include <cstdlib>
#include <future>
#include <optional>
#include <stdexcept>
#include <thread>

using namespace ploutus::trade;
using namespace ploutus::trade::detail;
using namespace ploutus::protobuf;
using ploutus::i::receptor_i;
using ploutus::time::calendar_time_t;

namespace
{
    std::string owner_contract_key(const std::string& owner, const std::string& contract)
    {
        return owner + "|" + contract;
    }

    std::string exchange_key(const std::string& contract, const std::string& exchange_id)
    {
        return contract + "|" + order_journal_t::clean(exchange_id);
    }

    std::string daily_journal_path(const std::string& dir, const std::string& account, const std::string& day)
    {
        std::string path;
        path.reserve(dir.size() + account.size() + day.size() + 16);
        path.append(dir.empty() ? "." : dir).append("/orders_").append(account).append("_").append(day).append(".log");
        return path;
    }

    // 把一笔带符号成交并入净持仓（均价：加仓加权，减仓不变，反手取成交价）
    void add_fill(strategy_position_state_t& state, const int64_t delta, const double price)
    {
        if (delta == 0) return;

        const int64_t before = state.volume;
        const int64_t after = before + delta;
        if (before == 0 || (before > 0) == (delta > 0))
        {
            if (before == 0 || !std::isfinite(state.avg_filled_price))
            {
                state.avg_filled_price = price;
            }
            else
            {
                state.avg_filled_price = (state.avg_filled_price * static_cast<double>(std::llabs(before))
                    + price * static_cast<double>(std::llabs(delta))) / static_cast<double>(std::llabs(after));
            }
        }
        else if (after == 0)
        {
            state.avg_filled_price = NAN;
        }
        else if ((after > 0) != (before > 0))
        {
            state.avg_filled_price = price;
        }
        state.volume = after;
    }
} // namespace

void trade_server_t::post_external_order_report(const order_result_t& report)
{
    auto copy = std::make_shared<order_result_t>(report);
    post([this, copy]
    {
        const auto adopted = adopted_by_exch_.find(exchange_key(copy->contract(), copy->exchange_id()));
        if (adopted != adopted_by_exch_.end())
        {
            handle_adopted_report(adopted->second, *copy);
            return;
        }

        ledger_->apply_external_order(copy->contract(), copy->exchange_id(), copy->target_px(),
            copy->remain_volume(), copy->done(), false);
    });
}

bool trade_server_t::open_journal(const std::string& path)
{
    if (actor_.on_worker()) throw std::logic_error("trade_server_t::open_journal must not be called from the worker thread");

    auto done = std::make_shared<std::promise<bool>>();
    auto future = done->get_future();
    const bool queued = post([this, path, done] { done->set_value(load_journal(path, true)); });
    return queued && future.get();
}

std::string trade_server_t::open_daily_journal(const std::string& dir, const std::string& account, const std::chrono::milliseconds wait)
{
    if (actor_.on_worker()) throw std::logic_error("trade_server_t::open_daily_journal must not be called from the worker thread");

    const auto deadline = std::chrono::steady_clock::now() + wait;
    for (;;)
    {
        // 空：柜台还没给交易日；空串：给了但文件打不开
        const auto opened = call_on_worker([this, &dir, &account]() -> std::optional<std::string>
        {
            if (td_trading_day_.empty()) return std::nullopt;

            if (!alert_source_set_) alert_source_ = "ts:" + account;

            const auto path = daily_journal_path(dir, account, td_trading_day_);
            if (!load_journal(path, true)) return std::string();

            journal_dir_ = dir;
            journal_account_ = account;
            return path;
        });
        if (opened) return *opened;

        if (std::chrono::steady_clock::now() >= deadline)
        {
            PLOUTUS_LOGE("{} no trading day from Td within {} ms, order journal not opened dir={} account={}", tag_,
                wait.count(), dir, account);
            post([this, waited = wait.count(), account]
            {
                alert(monitor::severity_t::critical, "journal_open_failed", fmt::format("no trading day from Td within {} ms, "
                    "order journal not opened, restart recovery unavailable account={}", waited, account));
            });
            return std::string();
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
}

std::string trade_server_t::td_trading_day()
{
    return call_on_worker([this] { return td_trading_day_; });
}

void trade_server_t::on_trading_day(const std::string& day)
{
    if (day == td_trading_day_) return;

    const auto previous = td_trading_day_;
    td_trading_day_ = day;
    // 第一次登录：按交易日的流水由 open_daily_journal 打开
    if (previous.empty()) return;

    PLOUTUS_LOGW("{} trading day changed {} -> {} live_orders={} halted={}", tag_, previous, day, orders_.size(), guard_.halted());
    if (!journal_dir_.empty())
    {
        const auto path = daily_journal_path(journal_dir_, journal_account_, day);
        if (load_journal(path, false)) return;

        PLOUTUS_LOGE("{} cannot open order journal of the new trading day, still writing the old one path={}", tag_, path);
        alert(monitor::severity_t::critical, "journal_open_failed", "cannot open order journal of the new trading day, still writing the old one path=" + path);
    }
    guard_.start_trading_day({});
}

bool trade_server_t::load_journal(const std::string& path, const bool recover)
{
    auto journal = std::make_unique<order_journal_t>();
    if (!journal->open(path))
    {
        if (recover) alert(monitor::severity_t::critical, "journal_open_failed", "cannot open order journal path=" + path);
        return false;
    }

    seed_order_ids(journal->max_ts_id() + 1);
    recovered_positions_.clear();
    if (recover) recovery_candidates_.clear();
    // 本交易日已发往柜台的报单 / 撤单笔数接着计，重启不清零
    std::map<std::string, account_guard_t::counters_t> sent;
    size_t unfinished = 0;
    for (const auto& entry : journal->orders())
    {
        const auto& order = entry.second;
        // 换交易日后旧单的回报也记在新文件里，没有下单行，不算笔数
        if (!order.has_place) continue;

        auto& counters = sent[order.contract];
        ++counters.orders;
        counters.cancels += order.cancel_requests;

        if (order.filled != 0)
        {
            add_fill(recovered_positions_[owner_contract_key(order.owner, order.contract)], order.filled,
                std::isfinite(order.avg_px) && order.avg_px > 0 ? order.avg_px : order.price);
        }

        if (order.done) continue;

        ++unfinished;
        if (recover) recovery_candidates_.push_back(order);
    }

    if (recover)
    {
        guard_.restore(sent);
        recovery_pending_ = !recovery_candidates_.empty();
    }
    else
    {
        guard_.start_trading_day(sent);
    }
    PLOUTUS_LOGI("{} journal opened path={} orders={} unfinished={} next_order_id={} contracts={} recover={}", tag_, path,
        journal->orders().size(), unfinished, journal->max_ts_id() + 1, sent.size(), recover);
    journal_ = std::move(journal);
    return true;
}

void trade_server_t::claim_orders(const std::string& owner, const std::string& contract,
    std::shared_ptr<receptor_i> receptor, claim_callback_t on_claimed)
{
    if (!receptor || !on_claimed) return;

    post([this, owner, contract, receptor = std::move(receptor), on_claimed = std::move(on_claimed)]() mutable
    {
        remember_session_listener(receptor);
        pending_claim_t claim{owner, contract, std::move(receptor), std::move(on_claimed)};
        if (!journal_)
        {
            claim.on_claimed(recovered_owner_state_t{});
            return;
        }

        if (recovery_pending_)
        {
            pending_claims_.push_back(std::move(claim));
            return;
        }
        complete_claim(claim);
    });
}

void trade_server_t::journal_place(const uint64_t id, const place_order_t& order, const std::shared_ptr<receptor_i>& owner,
                                   const uint64_t td_id, const std::string& session)
{
    if (!journal_) return;

    const auto* named = dynamic_cast<const i::order_owner_name_i*>(owner.get());
    journal_->record_place(id, named ? named->order_owner_name() : std::string(), order, td_id, session);
}

void trade_server_t::recover_from_snapshot(const query_placeorder_t* orders)
{
    if (!recovery_pending_) return;

    if (!orders)
    {
        PLOUTUS_LOGE("{} cannot verify {} unfinished orders from last run without open orders snapshot, "
            "they are not adopted", tag_, recovery_candidates_.size());
        alert(monitor::severity_t::critical, "recovery_mismatch", fmt::format("cannot verify {} unfinished orders from last run "
            "without open orders snapshot, they are not adopted; check the counter by hand", recovery_candidates_.size()));
    }
    else
    {
        for (const auto& entry : recovery_candidates_)
        {
            const query_placeorder_t::info_t* row = nullptr;
            for (const auto& info : orders->info())
            {
                const bool same_exchange_id = !entry.exch_id.empty() && info.contract() == entry.contract
                    && order_journal_t::clean(info.exchange_id()) == entry.exch_id;
                const bool same_order_ref = entry.td_id != 0 && !entry.session.empty()
                    && info.has_local_id() && info.local_id() == entry.td_id
                    && order_journal_t::clean(info.broker_session()) == entry.session;
                if (same_exchange_id || same_order_ref)
                {
                    row = &info;
                    break;
                }
            }

            if (!row)
            {
                // 查询只返回当日委托：查不到说明柜台没收到，或已不在当日（不会再变化）
                PLOUTUS_LOGW("{} order from last run not found at counter, treat as done ts_id={} td_id={} "
                    "exch_id={} filled={}", tag_, entry.ts_id, entry.td_id, entry.exch_id, entry.filled);
                order_result_t final_result;
                final_result.set_status(order_result_t::CANCEL);
                final_result.set_filled_volume(entry.filled);
                final_result.set_cancel_volume(entry.volume - entry.filled);
                final_result.set_remain_volume(0);
                final_result.set_done(true);
                final_result.set_exchange_id(entry.exch_id);
                journal_->record_report(entry.ts_id, final_result);
                continue;
            }

            const int64_t delta = row->filled_volume() - entry.filled;
            if (delta != 0) add_fill(recovered_positions_[owner_contract_key(entry.owner, entry.contract)], delta, entry.price);

            if (row->done() || row->remain_volume() == 0)
            {
                order_result_t final_result;
                final_result.set_status(row->filled_volume() == entry.volume ? order_result_t::FILLED : order_result_t::CANCEL);
                final_result.set_filled_volume(row->filled_volume());
                final_result.set_cancel_volume(row->cancel_volume());
                final_result.set_remain_volume(0);
                final_result.set_done(true);
                if (row->has_avg_filled_px()) final_result.set_avg_filled_px(row->avg_filled_px());
                final_result.set_exchange_id(row->exchange_id());
                journal_->record_report(entry.ts_id, final_result);
                PLOUTUS_LOGI("{} order from last run finished while offline ts_id={} filled={}", tag_,
                    entry.ts_id, row->filled_volume());
                continue;
            }
            adopt_recovered_order(entry, *row);
        }
    }

    recovery_candidates_.clear();
    recovery_pending_ = false;
    auto claims = std::move(pending_claims_);
    pending_claims_.clear();
    for (auto& claim : claims)
    {
        complete_claim(claim);
    }
}

void trade_server_t::adopt_recovered_order(const journal_order_t& entry, const query_placeorder_t::info_t& row)
{
    if (row.has_target_vo() && row.target_vo() != entry.volume)
    {
        PLOUTUS_LOGE("{} order from last run does not match counter, not adopted ts_id={} volume={} counter_volume={}",
            tag_, entry.ts_id, entry.volume, row.target_vo());
        alert(monitor::severity_t::critical, "recovery_mismatch", fmt::format("order from last run does not match counter, not adopted "
            "ts_id={} contract={} volume={} counter_volume={}", entry.ts_id, entry.contract, entry.volume, row.target_vo()));
        return;
    }

    place_order_t order;
    order.set_contract(entry.contract);
    order.set_price(entry.price);
    order.set_volume(entry.volume);
    order.set_direction(entry.direction);
    order.set_time_condition(entry.time_condition);

    order_result_t current;
    current.set_local_id(entry.ts_id);
    current.set_contract(entry.contract);
    current.set_exchange_id(row.exchange_id());
    current.set_status(row.filled_volume() != 0 ? order_result_t::PARTIAL : order_result_t::ACCEPT);
    current.set_done(false);
    current.set_direction(entry.direction);
    current.set_time_condition(entry.time_condition);
    current.set_target_px(entry.price);
    current.set_target_vo(entry.volume);
    current.set_filled_volume(row.filled_volume());
    current.set_cancel_volume(row.cancel_volume());
    current.set_remain_volume(row.remain_volume());
    current.set_broker_session(row.broker_session());
    if (row.has_avg_filled_px() && row.filled_volume() != 0) current.set_avg_filled_px(row.avg_filled_px());

    ledger_->adopt_order(entry.ts_id, order, current, 0);
    ledger_->mark_own_order(entry.contract, row.exchange_id());

    order_state_t context;
    context.receptor = std::make_shared<td_receptor_t>(self_weak_, td_receptor_t::role_t::order, entry.ts_id);
    context.ready_to_cancel = true;        // 柜台已有交易所编号
    context.broker_session = row.broker_session();
    context.journal_bound = true;          // 流水里已有 bind 行
    context.journal_session_bound = true;
    orders_.add(entry.ts_id, std::move(context));

    adopted_order_t adopted;
    adopted.owner = entry.owner;
    adopted.contract = entry.contract;
    adopted.exch_id = row.exchange_id();
    adopted.td_id = row.has_local_id() ? row.local_id() : entry.td_id;
    adopted.filled_counted = row.filled_volume();
    adopted_by_exch_[exchange_key(entry.contract, row.exchange_id())] = entry.ts_id;
    adopted_orders_[entry.ts_id] = std::move(adopted);

    journal_->record_report(entry.ts_id, current);
    PLOUTUS_LOGI("{} adopted order from last run ts_id={} owner={} contract={} remain={} exch_id={}", tag_,
        entry.ts_id, entry.owner, entry.contract, row.remain_volume(), order_journal_t::clean(row.exchange_id()));
}

void trade_server_t::handle_adopted_report(const uint64_t ts_id, order_result_t report)
{
    const auto adopted = adopted_orders_.find(ts_id);
    if (adopted == adopted_orders_.end()) return;

    // 外部委托回报不带状态 / 方向：按累计量补齐后走正常回报流程
    const auto latest = ledger_->order_result(ts_id);
    report.set_local_id(adopted->second.td_id);
    report.set_direction(latest.direction());
    report.set_time_condition(latest.time_condition());
    report.set_cancel_ready(true);
    if (report.done())
    {
        report.set_status(report.filled_volume() == latest.target_vo() ? order_result_t::FILLED : order_result_t::CANCEL);
    }
    else
    {
        report.set_status(report.filled_volume() != 0 ? order_result_t::PARTIAL : order_result_t::ACCEPT);
    }

    if (!adopted->second.claimed && report.filled_volume() != adopted->second.filled_counted)
    {
        // 认领前的成交记到恢复持仓里，认领时一并交给策略
        add_fill(recovered_positions_[owner_contract_key(adopted->second.owner, adopted->second.contract)],
            report.filled_volume() - adopted->second.filled_counted, latest.target_px());
        adopted->second.filled_counted = report.filled_volume();
    }

    handle_order_report(ts_id, report);
    if (report.done() && !orders_.contains(ts_id))
    {
        adopted_by_exch_.erase(exchange_key(adopted->second.contract, adopted->second.exch_id));
        adopted_orders_.erase(adopted);
    }
}

void trade_server_t::cancel_adopted_order(const uint64_t ts_id, order_state_t&)
{
    const auto adopted = adopted_orders_.find(ts_id);
    if (adopted == adopted_orders_.end()) return;

    // 不置 cancel_in_flight：交易所端的撤单拒绝柜台不一定回报，策略可以再撤。
    // local_id 置 0：旧会话的 OrderRef 在本会话可能重号，柜台按交易所编号撤
    cancel_order_t cancel;
    cancel.set_local_id(0);
    cancel.set_exchange_id(adopted->second.exch_id);
    note_cancel_sent(ts_id, adopted->second.contract);
    msg_t request = { msg_t::EXT_ABT, &cancel };
    try
    {
        td_adapter_->send(request, adopted_cancel_receptor_);
    }
    catch (const std::exception& error)
    {
        PLOUTUS_LOGE("{} cancel of adopted order failed ts_id={} error={}", tag_, ts_id, error.what());
    }
    catch (...)
    {
        PLOUTUS_LOGE("{} cancel of adopted order failed ts_id={}", tag_, ts_id);
    }
}

void trade_server_t::handle_adopted_cancel_rejected(const order_result_t& report)
{
    const auto exch_id = order_journal_t::clean(report.exchange_id());
    for (const auto& entry : adopted_orders_)
    {
        if (order_journal_t::clean(entry.second.exch_id) != exch_id) continue;

        if (!orders_.contains(entry.first)) return;

        PLOUTUS_LOGW("{} cancel of adopted order rejected ts_id={} exch_id={}", tag_, entry.first, exch_id);
        auto rejected = ledger_->order_result(entry.first);
        rejected.set_status(order_result_t::CANCEL_REJECTED);
        rejected.set_done(false);
        rejected.set_volume(0);
        rejected.set_cancel(0);
        // 带上这次拒撤的时间：订单没有新回报时两次拒撤内容一样，策略会当重复回报丢掉，撤单中标记就清不掉、不再重撤
        rejected.set_timestamp(report.timestamp() != 0 ? report.timestamp() : calendar_time_t::local_time().nano_since_epoch());
        router_->route(rejected);
        return;
    }
}

void trade_server_t::complete_claim(pending_claim_t& claim)
{
    const auto owner = order_owner(claim.receptor);
    const auto owner_id = ledger_->owner_id(owner);

    recovered_owner_state_t state;
    const auto position = recovered_positions_.find(owner_contract_key(claim.owner, claim.contract));
    if (position != recovered_positions_.end())
    {
        state.volume = position->second.volume;
        state.avg_filled_price = position->second.avg_filled_price;
        if (state.volume != 0) ledger_->set_strategy_position(owner_id, claim.contract, position->second);
        recovered_positions_.erase(position);
    }

    std::vector<uint64_t> claimed;
    for (auto& entry : adopted_orders_)
    {
        auto& adopted = entry.second;
        if (adopted.claimed || adopted.owner != claim.owner || adopted.contract != claim.contract) continue;

        auto* const context = orders_.find(entry.first);
        if (context == nullptr) continue;

        adopted.claimed = true;
        ledger_->set_order_owner(entry.first, owner_id);
        context->owner = owner;
        router_->add(entry.first, claim.receptor);

        const auto latest = ledger_->order_result(entry.first);
        state.live_orders.push_back({entry.first, latest.remain_volume(), latest.target_px()});
        claimed.push_back(entry.first);
    }

    PLOUTUS_LOGI("{} orders claimed owner={} contract={} position={} live_orders={}", tag_, claim.owner,
        claim.contract, state.volume, state.live_orders.size());
    claim.on_claimed(state);

    for (const auto id : claimed)
    {
        auto accept = ledger_->order_result(id);
        accept.set_status(order_result_t::ACCEPT);
        accept.set_volume(0);
        accept.set_cancel(0);
        router_->route(accept);
    }
}
