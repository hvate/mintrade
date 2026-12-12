/*
 * 2026 Hvate
 * All rights reserved.
 *
 * trade_server_t.cpp — Ts 编排层实现（Actor / 单写者）：运行时、下单撤单、回报处理。
 * 启动快照查询见 trade_server_snapshot.cpp，订单流水与重启接管见 trade_server_recovery.cpp。
 * 并发契约（路线 A）：所有 public 入口 post 命令到 mailbox 即返回；
 * 唯一工作线程 run() 串行执行「view → check → place → add → td_adapter_->send」与
 * 「apply → route → clean」，并在该线程内同步回调策略 receptor。
 * 因此无业务锁、无锁内回调、无 ABBA：策略在 recv 里再 send 只是再 post 一条命令。
 */
#include "trade_server_t.h"
#include "trade_server_internal.h"

#include "ploutus/log/logger_t.h"
#include "ploutus/time/calendar_time_t.h"
#include "ploutus/protobuf/order_result_ops.h"
#include "ploutus/interface/order_recovery_i.h"
#include "ploutus/interface/order_owner_name_i.h"
#include "ploutus/interface/external_order_source_i.h"

#include <cmath>
#include <atomic>
#include <future>
#include <utility>
#include <cstdlib>
#include <stdexcept>
#include <algorithm>
#include <exception>

using namespace ploutus::trade;
using namespace ploutus::protobuf;
using namespace ploutus::trade::detail;
using ploutus::i::receptor_i;
using ploutus::time::calendar_time_t;

using ploutus::protobuf::msg_t;
using ploutus::protobuf::query_order_t;
using ploutus::protobuf::place_order_t;
using ploutus::protobuf::order_result_t;
using ploutus::protobuf::cancel_order_t;
using ploutus::protobuf::query_position_t;
using ploutus::protobuf::init_order_result;
using ploutus::protobuf::query_placeorder_t;
using ploutus::protobuf::batch_place_order_t;
using ploutus::protobuf::query_customercapital_t;

namespace
{
    const char* k_log_tag = "[trade_server]";

    // Ts 单号：进程内唯一；打开订单流水后从流水中最大值之后继续，重启不重号
    std::atomic<uint64_t> g_order_sequence{1};

    order_result_t make_reject_result(const uint64_t id, const place_order_t& order, const order_result_t::reject_reason_t reason)
    {
        order_result_t result;
        result.set_local_id(id);
        result.set_status(order_result_t::REJECT);
        result.set_reason(reason);
        result.set_done(true);
        result.set_contract(order.contract());
        result.set_exchange_id("");
        result.set_target_px(order.price());
        result.set_target_vo(order.volume());
        result.set_remain_volume(0);
        result.set_filled_volume(0);
        result.set_cancel_volume(0);
        result.set_direction(order.direction());
        result.set_time_condition(order.time_condition());
        return result;
    }

    // 保证金估不出来（无穷大）时说明原因；顺序同 estimate_margin / contract_margin_cost 的判断
    const char* margin_hint(const ledger_view_t& view, const double margin)
    {
        if (std::isfinite(margin))
        {
            return "";
        }

        if (!view.pos.long_margin_known || !view.pos.short_margin_known)
        {
            return " hint=position margin unknown on this contract: risk.conf positions do not match CTP (see [order_ledger] lines at startup)";
        }

        if (view.margin_rate < 0.0)
        {
            return " hint=no margin rate for this contract in risk.conf";
        }

        if (!std::isfinite(view.total_margin_cost))
        {
            return " hint=position margin unknown on another contract (see [order_ledger] lines at startup)";
        }
        return " hint=margin not computable";
    }

    // 拆单各段，打日志用：方向:手数，逗号分隔
    std::string describe_legs(const std::vector<order_leg_t>& legs)
    {
        if (legs.empty())
        {
            return "none";
        }

        std::string text;
        for (const auto& leg : legs)
        {
            text += (text.empty() ? "" : ",") + place_order_t::direction_t_Name(leg.direction) + ":" + std::to_string(leg.volume);
        }
        return text;
    }

    // Ts 准入拒单：打出原因名称和判断用到的账本数字，不必再去翻代码
    void log_reject(const place_order_t& order, const ledger_view_t& view, const decision_t& decision,
                    const order_result_t::reject_reason_t reason)
    {
        const position_snapshot_t& pos = view.pos;
        // 拆单时保证金只算开仓那一段
        const int64_t opening = decision.legs().empty() ? order.volume() : decision.open_volume(order.volume());
        const double margin = estimate_margin(view, order.price(), opening);
        PLOUTUS_LOGW("{} order rejected reason={} contract={} volume={} price={} direction={} legs={} "
            "margin_estimate={:.2f} margin_budget={:.2f} total_margin_cost={:.2f} margin_rate={} "
            "position long_yd/td={}/{} short_yd/td={}/{} long_margin_known={} short_margin_known={} "
            "max_size={} max_net_size={} price_limit={}-{}{}",
            k_log_tag, order_result_t::reject_reason_t_Name(reason), order.contract(), order.volume(), order.price(),
            place_order_t::direction_t_Name(decision.direction()), describe_legs(decision.legs()),
            margin, view.margin_budget, view.total_margin_cost, view.margin_rate,
            pos.bought_yesterday, pos.bought, pos.shorten_yesterday, pos.shorten,
            pos.long_margin_known, pos.short_margin_known,
            view.max_size, view.max_net_size, view.min_price, view.max_price,
            reason == order_result_t::EXCEED_MARGIN ? margin_hint(view, margin) : "");
    }
} // namespace

uint64_t ploutus::trade::detail::next_order_id()
{
    return g_order_sequence.fetch_add(1, std::memory_order_relaxed);
}

void ploutus::trade::detail::seed_order_ids(const uint64_t next)
{
    auto current = g_order_sequence.load(std::memory_order_relaxed);
    while (current < next && !g_order_sequence.compare_exchange_weak(current, next, std::memory_order_relaxed))
    {
    }
}

std::shared_ptr<receptor_i> ploutus::trade::detail::order_owner(const std::shared_ptr<receptor_i>& receptor)
{
    const auto* forwarded = dynamic_cast<const order_owner_receptor_i*>(receptor.get());
    return forwarded ? forwarded->order_owner() : receptor;
}

trade_server_t::trade_server_t(std::shared_ptr<i::sender_i> td, const bool allow_close_today)
  : td_adapter_(std::move(td)), allow_close_today_(allow_close_today)
{
    ledger_ = std::make_shared<order_ledger_t>(allow_close_today_);
    router_ = std::make_shared<order_router_t>();

    rules_.add(std::make_unique<price_limit_rule_t>());
    rules_.add(std::make_unique<direction_rule_t>());
    rules_.add(std::make_unique<max_size_rule_t>());
    rules_.add(std::make_unique<margin_rule_t>());
    rules_.add(std::make_unique<self_trade_rule_t>());
}

std::shared_ptr<trade_server_t> trade_server_t::new_trade_server(std::shared_ptr<i::sender_i> td, const bool allow_close_today)
{
    // 公开句柄的最后一个持有者触发关停。线程单独持有运行对象，直到已入队的工作执行完毕。
    auto runtime = std::shared_ptr<trade_server_t>(new trade_server_t(std::move(td), allow_close_today));
    auto self = std::shared_ptr<trade_server_t>(runtime.get(), [runtime](trade_server_t*) mutable
    {
        runtime->stop();
        runtime.reset();
    });
    runtime->self_weak_ = self;
    runtime->snapshot_receptor_ = std::make_shared<td_receptor_t>(self, td_receptor_t::role_t::snapshot);
    runtime->adopted_cancel_receptor_ = std::make_shared<td_receptor_t>(self, td_receptor_t::role_t::adopted_cancel);
    if (auto* source = dynamic_cast<i::external_order_source_i*>(runtime->td_adapter_.get()))
    {
        source->set_external_order_receptor(runtime->snapshot_receptor_);
    }
    else
    {
        PLOUTUS_LOGW("{} Td does not report external orders, self-trade check only sees orders of this Ts", k_log_tag);
    }
    runtime->worker_ = std::thread([runtime] { runtime->run(); });
    return self;
}

trade_server_t::~trade_server_t() = default;

void trade_server_t::stop()
{
    {
        std::unique_lock<std::mutex> lock(mailbox_mutex_);
        if (stopping_)
        {
            return;
        }
        stopping_ = true;
    }
    mailbox_cv_.notify_all();
    if (worker_.joinable())
    {
        if (worker_.get_id() == std::this_thread::get_id())
        {
            worker_.detach();
        }
        else
        {
            worker_.join();
        }
    }
}

void trade_server_t::run()
{
    for (;;)
    {
        std::function<void()> job;
        {
            std::unique_lock<std::mutex> lock(mailbox_mutex_);
            const auto work_ready = [this] { return stopping_ || !mailbox_.empty(); };
            const bool reconcile_armed = !pending_requests_.empty() || !suspect_orders_.empty();
            if (!reconcile_armed && !snapshot_retry_armed_ && !capital_check_armed_)
            {
                mailbox_cv_.wait(lock, work_ready);
            }
            else
            {
                auto deadline = std::chrono::steady_clock::time_point::max();
                if (reconcile_armed)
                {
                    deadline = std::min(deadline, next_reconciliation_);
                }

                if (snapshot_retry_armed_)
                {
                    deadline = std::min(deadline, next_snapshot_retry_);
                }

                if (capital_check_armed_)
                {
                    deadline = std::min(deadline, next_capital_check_);
                }
                mailbox_cv_.wait_until(lock, deadline, work_ready);
            }

            if (!stopping_ && snapshot_retry_armed_ && std::chrono::steady_clock::now() >= next_snapshot_retry_)
            {
                snapshot_retry_armed_ = false;
                job = [this] { retry_snapshots(); };
            }
            else if (!stopping_ && capital_check_armed_ && std::chrono::steady_clock::now() >= next_capital_check_)
            {
                capital_check_armed_ = false;
                job = [this] { run_capital_check(); };
            }
            else if (!stopping_ && reconcile_armed && std::chrono::steady_clock::now() >= next_reconciliation_)
            {
                next_reconciliation_ = std::chrono::steady_clock::now() + std::chrono::seconds(3);
                job = [this] { reconcile_next_order(); };
            }
            else if (mailbox_.empty())
            {
                if (stopping_)
                {
                    return;
                }
                continue;
            }
            else
            {
                job = std::move(mailbox_.front());
                mailbox_.pop_front();
            }
            ++active_jobs_;
        }

        try
        {
            job();
        }
        catch (const std::exception& error)
        {
            PLOUTUS_LOGE("{} exception in worker command error={}", k_log_tag, error.what());
        }
        catch (...)
        {
            PLOUTUS_LOGE("{} unknown exception in worker command", k_log_tag);
        }
        {
            std::lock_guard<std::mutex> lock(mailbox_mutex_);
            --active_jobs_;
        }
        mailbox_cv_.notify_all();
    }
}


bool trade_server_t::post(std::function<void()> job)
{
    {
        std::unique_lock<std::mutex> lock(mailbox_mutex_);
        if (stopping_)
        {
            return false;
        }
        mailbox_.push_back(std::move(job));
    }
    mailbox_cv_.notify_all();
    return true;
}

template <typename F>
auto trade_server_t::call_on_worker(F fn) -> decltype(fn())
{
    if (worker_.get_id() == std::this_thread::get_id())
    {
        return fn();
    }

    auto promise = std::make_shared<std::promise<decltype(fn())>>();
    auto result = promise->get_future();
    if (!post([promise, fn] { promise->set_value(fn()); }))
    {
        throw std::runtime_error("trade_server_t is stopping");
    }
    return result.get();
}

std::map<uint64_t, trade_server_t::pending_request_t> trade_server_t::pending_requests()
{
    return call_on_worker([this] { return pending_requests_; });
}

void trade_server_t::reconcile_next_order()
{
    // 结果未知的请求和待核对订单一起轮询，按 Ts 单号轮转
    const auto first_after = [this](const uint64_t last, const bool inclusive) -> std::optional<uint64_t>
    {
        std::optional<uint64_t> best;
        const auto pending = inclusive ? pending_requests_.lower_bound(last) : pending_requests_.upper_bound(last);
        if (pending != pending_requests_.end())
        {
            best = pending->first;
        }

        const auto suspect = inclusive ? suspect_orders_.lower_bound(last) : suspect_orders_.upper_bound(last);
        if (suspect != suspect_orders_.end() && (!best || suspect->first < *best))
        {
            best = suspect->first;
        }
        return best;
    };

    auto next = first_after(last_reconciled_id_, false);
    if (!next)
    {
        next = first_after(0, true);
    }

    if (!next)
    {
        return;
    }
    last_reconciled_id_ = *next;

    auto* recovery = dynamic_cast<i::order_recovery_i*>(td_adapter_.get());
    const auto suspect = suspect_orders_.find(*next);
    if (suspect != suspect_orders_.end())
    {
        auto& entry = suspect->second;
        ++entry.attempts;
        if (entry.attempts % 20 == 0)
        {
            const auto info = describe_unresolved(*next);
            PLOUTUS_LOGE("{} order still unresolved after inconsistent terminal report, margin stays reserved ts_id={} "
                "contract={} seconds={:.0f} attempts={} reconcile={} known_filled={} original={}",
                k_log_tag, *next, info.contract, info.seconds_unresolved, entry.attempts,
                recovery ? "query" : "unsupported", info.known_filled, info.original);
        }
    }

    if (!recovery)
    {
        return;
    }

    uint64_t td_id = 0;
    const auto context = orders_.find(*next);
    if (context != orders_.end() && ledger_->find_td_id(*next, td_id))
    {
        recovery->reconcile_order(td_id, context->second.broker_session, ledger_->order_result(*next).contract(),
            context->second.receptor);
    }
}

trade_server_t::unresolved_order_t trade_server_t::describe_unresolved(const uint64_t ts_id) const
{
    unresolved_order_t info;
    info.ts_id = ts_id;
    const auto suspect = suspect_orders_.find(ts_id);
    if (suspect != suspect_orders_.end())
    {
        info.rejected_report = suspect->second.last_report;
        info.reconcile_attempts = suspect->second.attempts;
        info.seconds_unresolved = std::chrono::duration<double>(std::chrono::steady_clock::now() - suspect->second.since).count();
    }

    if (ledger_->has_order(ts_id))
    {
        const auto known = ledger_->order_result(ts_id);
        info.contract = known.contract();
        info.original = known.target_vo();
        info.known_filled = known.filled_volume();
        info.known_canceled = known.cancel_volume();
    }
    return info;
}

std::vector<trade_server_t::unresolved_order_t> trade_server_t::unresolved_orders()
{
    return call_on_worker([this]
    {
        std::vector<unresolved_order_t> orders;
        for (const auto& entry : suspect_orders_)
        {
            orders.push_back(describe_unresolved(entry.first));
        }
        return orders;
    });
}

bool trade_server_t::force_complete_order(const uint64_t ts_id, const int64_t filled_lots, const double avg_filled_px)
{
    return call_on_worker([this, ts_id, filled_lots, avg_filled_px]
    {
        return force_complete_now(ts_id, filled_lots, avg_filled_px);
    });
}

bool trade_server_t::force_complete_now(const uint64_t ts_id, const int64_t filled_lots, const double avg_filled_px)
{
    const auto context = orders_.find(ts_id);
    if (context == orders_.end() || !ledger_->has_order(ts_id))
    {
        PLOUTUS_LOGE("{} force_complete_order rejected, no live order ts_id={}", k_log_tag, ts_id);
        return false;
    }

    const auto known = ledger_->order_result(ts_id);
    const int64_t original = known.target_vo();
    const int64_t known_filled_lots = std::llabs(known.filled_volume());
    const int64_t max_filled_lots = std::llabs(original) - std::llabs(known.cancel_volume());
    if (original == 0 || filled_lots < known_filled_lots || filled_lots > max_filled_lots)
    {
        PLOUTUS_LOGE("{} force_complete_order rejected, filled lots out of range ts_id={} filled_lots={} "
            "known_filled={} known_cancel={} original={}",
            k_log_tag, ts_id, filled_lots, known.filled_volume(), known.cancel_volume(), original);
        return false;
    }

    if (filled_lots > known_filled_lots && std::isnan(avg_filled_px))
    {
        PLOUTUS_LOGE("{} force_complete_order rejected, avg_filled_px required for fills beyond the ledger ts_id={} "
            "filled_lots={} known_filled={}", k_log_tag, ts_id, filled_lots, known.filled_volume());
        return false;
    }

    const int64_t sign = original > 0 ? 1 : -1;
    const int64_t filled = filled_lots * sign;
    order_result_t report = known;
    report.set_status(filled == original ? order_result_t::FILLED : order_result_t::CANCEL);
    report.set_done(true);
    report.set_filled_volume(filled);
    report.set_cancel_volume(original - filled);
    report.set_remain_volume(0);
    if (!std::isnan(avg_filled_px))
    {
        report.set_avg_filled_px(avg_filled_px);
    }

    PLOUTUS_LOGW("{} order force-completed by operator ts_id={} contract={} status={} filled={}->{} cancel={}->{} "
        "original={} avg_filled_px={}",
        k_log_tag, ts_id, known.contract(), static_cast<int>(report.status()), known.filled_volume(), filled,
        known.cancel_volume(), report.cancel_volume(), original, report.avg_filled_px());

    if (adopted_orders_.count(ts_id) != 0)
    {
        // 接管的旧单另有恢复持仓、交易所编号索引要清，走它自己的回报入口
        handle_adopted_report(ts_id, report);
    }
    else if (!apply_order_report(ts_id, context->second, report))
    {
        PLOUTUS_LOGE("{} force_complete_order rejected by ledger ts_id={}", k_log_tag, ts_id);
        return false;
    }

    return orders_.find(ts_id) == orders_.end();
}

void trade_server_t::wait_idle()
{
    if (worker_.get_id() == std::this_thread::get_id())
    {
        throw std::logic_error("trade_server_t::wait_idle must not be called from the worker thread");
    }

    std::unique_lock<std::mutex> lock(mailbox_mutex_);
    mailbox_cv_.wait(lock, [this]
    {
        return stopping_ || (mailbox_.empty() && active_jobs_ == 0);
    });
}


void trade_server_t::send(msg_t& msg, std::shared_ptr<receptor_i> receptor)
{
    // 拷贝载荷：mailbox 异步执行，不能引用调用方栈上的 protobuf。
    switch (msg.type)
    {
        case msg_t::PLC_ORD:
            submit_order(*static_cast<const place_order_t*>(msg.buf), std::move(receptor));
            break;

        case msg_t::BAT_PLC_ORD:
        {
            auto batch = std::make_shared<batch_place_order_t>(*static_cast<batch_place_order_t*>(msg.buf));
            post([this, batch, receptor]
            {
                for (auto& order : *batch->mutable_order_list())
                {
                    place_order(next_order_id(), order, receptor);
                }
            });
            break;
        }

        case msg_t::ABT_ORD:
        case msg_t::EXT_ABT:
        {
            const bool external = msg.type == msg_t::EXT_ABT;
            auto cancel = std::make_shared<cancel_order_t>(*static_cast<cancel_order_t*>(msg.buf));
            post([this, cancel, receptor, external] { handle_cancel_request(*cancel, receptor, external); });
            break;
        }

        case msg_t::QUE_ORD:
        {
            auto query = std::make_shared<query_order_t>(*static_cast<query_order_t*>(msg.buf));
            post([this, query, receptor] { forward_query(*query, receptor); });
            break;
        }

        default:
            PLOUTUS_LOGW("{} send: unexpected msg type={}", k_log_tag, msg.type);
            break;
    }
}

void trade_server_t::recv(const msg_t& msg)
{
    switch (msg.type)
    {
        case msg_t::ORD_STS:
            PLOUTUS_LOGW("{} ignored order report without its submission receptor", k_log_tag);
            break;
        case msg_t::POS_STS:
        {
            auto report = std::make_shared<query_position_t>(*static_cast<const query_position_t*>(msg.buf));
            post([this, report] { on_position_report(*report); });
            break;
        }
        case msg_t::CUSCAP_STS:
        {
            auto report = std::make_shared<query_customercapital_t>(*static_cast<const query_customercapital_t*>(msg.buf));
            post([this, report] { on_capital_report(*report); });
            break;
        }
        case msg_t::PLCORD_STS:
        {
            auto report = std::make_shared<query_placeorder_t>(*static_cast<const query_placeorder_t*>(msg.buf));
            post([this, report] { on_open_orders_report(*report); });
            break;
        }
        default:
            PLOUTUS_LOGW("{} unexpected msg type={}", k_log_tag, msg.type);
            break;
    }
}

uint64_t trade_server_t::submit_order(const place_order_t& order, std::shared_ptr<receptor_i> receptor)
{
    if (!receptor)
    {
        return 0;
    }

    const auto ts_id = next_order_id();
    auto request = std::make_shared<place_order_t>(order);
    const bool queued = post([this, ts_id, request, receptor = std::move(receptor)]
    {
        place_order(ts_id, *request, receptor);
    });
    return queued ? ts_id : 0;
}

void trade_server_t::post_order_report(uint64_t ts_id, const order_result_t& report)
{
    auto copy = std::make_shared<order_result_t>(report);
    post([this, ts_id, copy] { handle_order_report(ts_id, *copy); });
}

void trade_server_t::reload_config()
{
    post([this]
    {
        ledger_->reload_config();
        schedule_capital_check();
    });
}

void trade_server_t::reload_position()
{
    post([this]
    {
        ledger_->reload_position();
        position_snapshot_applied_ = false;
        capital_snapshot_applied_ = false;
    });
}

void trade_server_t::reset_margin(const long diff)
{
    post([this, diff] { ledger_->reset_margin(diff); });
}

void trade_server_t::update_price_limits(const std::string& contract, const double max_price, const double min_price)
{
    post([this, contract, max_price, min_price] { ledger_->update_price_limits(contract, max_price, min_price); });
}

void trade_server_t::log_position(const std::string& contract)
{
    post([this, contract]
    {
        const auto view = ledger_->view(contract);
        const auto& pos = view.pos;
        PLOUTUS_LOGI("{} position contract={} long_yd={} short_yd={} long_td={} short_td={} "
            "buying={} shorting={} selling_yd={} covering_yd={} selling_td={} covering_td={} "
            "margin_cost={} total_margin_cost={} margin_budget={}", k_log_tag, contract,
            pos.bought_yesterday, pos.shorten_yesterday, pos.bought, pos.shorten,
            pos.buying, pos.shorting, pos.selling_yesterday, pos.covering_yesterday, pos.selling, pos.covering,
            pos.margin_cost, view.total_margin_cost, view.margin_budget);
    });
}

strategy_position_state_t trade_server_t::strategy_position(const std::string& contract, std::shared_ptr<receptor_i> receptor)
{
    return call_on_worker([this, contract, receptor]
    {
        return receptor ? ledger_->strategy_position(ledger_->owner_id(receptor), contract) : strategy_position_state_t{};
    });
}

int64_t trade_server_t::strategy_inflight_volume(const std::string& contract, std::shared_ptr<receptor_i> receptor)
{
    return call_on_worker([this, contract, receptor]
    {
        return receptor ? ledger_->strategy_inflight_volume(ledger_->owner_id(receptor), contract) : int64_t{0};
    });
}

bool trade_server_t::has_receptor_for_test(const uint64_t id)
{
    return call_on_worker([this, id] { return router_->has_receptor_for_test(id); });
}

void trade_server_t::place_order(uint64_t ts_id, place_order_t& order,
                                        const std::shared_ptr<receptor_i>& receptor)
{
    const auto submitted_at = calendar_time_t::local_time().nano_since_epoch();
    const auto owner = order_owner(receptor);
    if (!owner)
    {
        return;
    }

    const auto decision = admit_order(order, ts_id, receptor);
    if (!decision)
    {
        return;
    }

    if (!decision->legs().empty())
    {
        place_split_order(ts_id, order, *decision, submitted_at, receptor, owner);
        return;
    }

    order.set_direction(decision->direction());
    auto& context = track_order(ts_id, order, *decision, submitted_at, owner);
    router_->add(ts_id, receptor);
    msg_t request = { msg_t::PLC_ORD, &order };
    send_to_td(ts_id, request, context);
}

trade_server_t::order_state_t& trade_server_t::track_order(const uint64_t id, const place_order_t& order, const decision_t& decision,
                                                           const uint64_t now, const std::shared_ptr<receptor_i>& owner)
{
    order_result_t init_result;
    init_order_result(init_result, order, id, now);
    ledger_->place(id, decision, order, init_result, ledger_->owner_id(owner));
    journal_place(id, order, owner);

    order_state_t fresh;
    fresh.receptor = std::make_shared<td_receptor_t>(self_weak_, td_receptor_t::role_t::order, id);
    fresh.owner = owner;
    return orders_.emplace(id, std::move(fresh)).first->second;
}

void trade_server_t::place_split_order(const uint64_t parent_id, const place_order_t& order, const decision_t& decision,
                                       const uint64_t now, const std::shared_ptr<receptor_i>& receptor,
                                       const std::shared_ptr<receptor_i>& owner)
{
    split_order_t split;
    split.order = order;
    split.owner = owner;
    std::vector<place_order_t> children;
    std::string legs_text;
    for (const auto& leg : decision.legs())
    {
        place_order_t child = order;
        child.set_volume(leg.volume);
        child.set_direction(leg.direction);
        const uint64_t child_id = next_order_id();
        track_order(child_id, child, decision_t(leg.direction), now, owner);
        split_parent_[child_id] = parent_id;

        split_leg_t state;
        state.ts_id = child_id;
        state.direction = leg.direction;
        state.volume = leg.volume;
        split.legs.push_back(state);
        children.push_back(std::move(child));
        legs_text += (legs_text.empty() ? "" : ",") + place_order_t::direction_t_Name(leg.direction) + ":"
            + std::to_string(leg.volume) + ":" + std::to_string(child_id);
    }

    PLOUTUS_LOGI("{} order split ts_id={} contract={} volume={} price={} direction={} legs={}",
        k_log_tag, parent_id, order.contract(), order.volume(), order.price(),
        place_order_t::direction_t_Name(order.direction()), legs_text);

    const auto& legs = split_orders_.emplace(parent_id, std::move(split)).first->second.legs;
    router_->add(parent_id, receptor);
    for (std::size_t i = 0; i < legs.size(); ++i)
    {
        const auto context = orders_.find(legs[i].ts_id);
        if (context != orders_.end())
        {
            msg_t request = { msg_t::PLC_ORD, &children[i] };
            send_to_td(legs[i].ts_id, request, context->second);
        }
    }
}

void trade_server_t::send_to_td(uint64_t ts_id, msg_t& request, const order_state_t& context)
{
    try
    {
        td_adapter_->send(request, context.receptor);
        return;
    }
    catch (const std::exception& error)
    {
        PLOUTUS_LOGE("{} Td request outcome unknown ts_id={} type={} error={}", k_log_tag, ts_id, request.type, error.what());
    }
    catch (...)
    {
        PLOUTUS_LOGE("{} Td request outcome unknown ts_id={} type={}", k_log_tag, ts_id, request.type);
    }
    pending_requests_[ts_id] = request.type == msg_t::PLC_ORD ? pending_request_t::place : pending_request_t::cancel;
}

void trade_server_t::handle_cancel_request(cancel_order_t& cancel, std::shared_ptr<receptor_i> receptor, const bool external)
{
    if (external)
    {
        msg_t out = { msg_t::EXT_ABT, &cancel };
        td_adapter_->send(out, receptor);
        return;
    }

    const auto context = orders_.find(cancel.local_id());
    if (!receptor)
    {
        return;
    }

    const auto owner = order_owner(receptor);
    const auto split = split_orders_.find(cancel.local_id());
    if (split != split_orders_.end() && owner && split->second.owner.lock() == owner)
    {
        cancel_split_order(split->second, cancel);
        return;
    }

    if (context == orders_.end() || !owner || context->second.owner.lock() != owner)
    {
        order_result_t reject;
        reject.set_local_id(cancel.local_id());
        reject.set_exchange_id(cancel.exchange_id());
        reject.set_contract("");
        reject.set_target_px(0.0);
        reject.set_target_vo(0);
        reject.set_remain_volume(0);
        reject.set_filled_volume(0);
        reject.set_cancel_volume(0);
        reject.set_status(order_result_t::REJECT);
        reject.set_done(true);
        reject.set_direction(place_order_t::OPEN);
        reject.set_time_condition(place_order_t::IOC);
        receptor->recv(msg_t{ msg_t::ORD_STS, &reject });
        return;
    }

    if (context->second.cancel_in_flight)
    {
        return;
    }

    if (!context->second.ready_to_cancel)
    {
        context->second.deferred_cancel = cancel;
        return;
    }

    send_cancel(context->first, cancel, context->second);
}

void trade_server_t::cancel_split_order(split_order_t& split, const cancel_order_t& cancel)
{
    // 撤父单 = 撤所有还挂着的子单；每笔子单仍按自己的状态撤（未确认先挂起、撤单在途不重发）
    for (const auto& leg : split.legs)
    {
        const auto context = orders_.find(leg.ts_id);
        if (leg.done || context == orders_.end() || context->second.cancel_in_flight)
        {
            continue;
        }

        cancel_order_t child = cancel;
        child.set_local_id(leg.ts_id);
        child.set_exchange_id("");
        if (!context->second.ready_to_cancel)
        {
            context->second.deferred_cancel = child;
            continue;
        }
        send_cancel(leg.ts_id, child, context->second);
    }
}

void trade_server_t::send_cancel(uint64_t ts_id, const cancel_order_t& cancel, order_state_t& context)
{
    if (adopted_orders_.count(ts_id))
    {
        cancel_adopted_order(ts_id, context);
        return;
    }

    uint64_t td_id = 0;
    if (!ledger_->find_td_id(ts_id, td_id))
    {
        PLOUTUS_LOGW("{} missing Td order id for cancel ts_id={}", k_log_tag, ts_id);
        return;
    }

    cancel_order_t mapped = cancel;
    mapped.set_local_id(td_id);
    const auto latest = ledger_->order_result(ts_id);
    if (!latest.exchange_id().empty())
    {
        mapped.set_exchange_id(latest.exchange_id());
    }

    context.cancel_in_flight = true;
    msg_t request = { msg_t::ABT_ORD, &mapped };
    send_to_td(ts_id, request, context);
}

void trade_server_t::forward_query(query_order_t& query, std::shared_ptr<receptor_i> receptor)
{
    msg_t out = { msg_t::QUE_ORD, &query };
    td_adapter_->send(out, receptor);
}

void trade_server_t::handle_order_report(uint64_t ts_id, const order_result_t& td_report)
{
    const auto context = orders_.find(ts_id);
    if (context == orders_.end())
    {
        PLOUTUS_LOGW("{} report has no active order ts_id={} td_id={}", k_log_tag, ts_id, td_report.local_id());
        return;
    }

    // 接管的旧单不进 Td 单号映射：新会话的 OrderRef 可能与旧会话重号
    const bool adopted = adopted_orders_.count(ts_id) != 0;
    if (!adopted && td_report.has_local_id())
    {
        if (!ledger_->bind_ids(td_report.local_id(), ts_id))
        {
            PLOUTUS_LOGW("{} conflicting order ids ts_id={} td_id={}", k_log_tag, ts_id, td_report.local_id());
            return;
        }
    }
    else if (!adopted && (td_report.status() != order_result_t::REJECT || !td_report.done()))
    {
        PLOUTUS_LOGW("{} report missing Td order id ts_id={}", k_log_tag, ts_id);
        return;
    }

    if (!td_report.broker_session().empty())
    {
        auto& session = context->second.broker_session;
        if (!session.empty() && session != td_report.broker_session())
        {
            return;
        }
        session = td_report.broker_session();
    }

    auto& bound = context->second;
    if (journal_ && td_report.has_local_id()
        && (!bound.journal_bound || (!bound.journal_session_bound && !bound.broker_session.empty())))
    {
        // 会话可能晚于 Td 单号到达（NEW 不带会话），到达后补记一行
        bound.journal_bound = true;
        bound.journal_session_bound = !bound.broker_session.empty();
        journal_->record_bind(ts_id, td_report.local_id(), bound.broker_session);
    }

    if (td_report.status() == order_result_t::NEW && !td_report.done())
    {
        return;
    }

    if (!apply_order_report(ts_id, bound, td_report))
    {
        on_rejected_report(ts_id, td_report);
    }
}

void trade_server_t::on_rejected_report(const uint64_t ts_id, const order_result_t& td_report)
{
    const auto known = ledger_->order_result(ts_id);
    if (!td_report.done())
    {
        // 未完结回报对不上多半是乱序到达的旧回报，订单仍按已确认的累计量继续
        PLOUTUS_LOGW("{} inconsistent cumulative order result ts_id={} status={} filled={} cancel={} remain={} "
            "known_filled={} known_cancel={} original={}",
            k_log_tag, ts_id, static_cast<int>(td_report.status()), td_report.filled_volume(), td_report.cancel_volume(),
            td_report.remain_volume(), known.filled_volume(), known.cancel_volume(), known.target_vo());
        return;
    }

    // 终态回报对不上：不按它结单（订单可能其实还挂着，之后的成交还要落账），保留订单和保证金占用，
    // 向柜台查询核对；查不回来就等人工结单。策略这期间收不到终态
    const auto now = std::chrono::steady_clock::now();
    const auto [suspect, inserted] = suspect_orders_.try_emplace(ts_id);
    if (inserted)
    {
        suspect->second.since = now;
        next_reconciliation_ = now;
    }
    suspect->second.last_report = td_report;

    const bool can_query = dynamic_cast<i::order_recovery_i*>(td_adapter_.get()) != nullptr;
    PLOUTUS_LOGE("{} terminal report inconsistent with ledger, order and margin stay reserved until reconciled "
        "or force_complete_order ts_id={} contract={} status={} filled={} cancel={} remain={} known_filled={} "
        "known_cancel={} original={} reconcile={}",
        k_log_tag, ts_id, known.contract(), static_cast<int>(td_report.status()), td_report.filled_volume(),
        td_report.cancel_volume(), td_report.remain_volume(), known.filled_volume(), known.cancel_volume(),
        known.target_vo(), can_query ? "query" : "unsupported");
}

bool trade_server_t::apply_order_report(const uint64_t ts_id, order_state_t& order, const order_result_t& td_report)
{
    const auto result = ledger_->apply_report(ts_id, td_report);
    if (!result)
    {
        return false;
    }

    if (journal_)
    {
        journal_->record_report(ts_id, *result);
    }

    const auto pending = pending_requests_.find(ts_id);
    if (pending != pending_requests_.end() && (pending->second == pending_request_t::place
        || result->done() || result->status() == order_result_t::CANCEL_REJECTED))
    {
        pending_requests_.erase(pending);
    }

    if (result->done())
    {
        // 只有真正结单才离开待核对表：重复的旧回报、撤单拒绝通知也能通过账本校验，但说明不了订单的去向
        suspect_orders_.erase(ts_id);
        ledger_->remove_order(ts_id);
        orders_.erase(ts_id);   // order 引用随之失效，下面不再使用
        deliver_report(ts_id, *result);
        return true;
    }

    order.ready_to_cancel = td_report.cancel_ready();
    if (result->status() == order_result_t::CANCEL_REJECTED)
    {
        order.cancel_in_flight = false;
    }

    if (order.ready_to_cancel && order.deferred_cancel)
    {
        auto cancel = std::move(*order.deferred_cancel);
        order.deferred_cancel.reset();
        send_cancel(ts_id, cancel, order);
    }
    deliver_report(ts_id, *result);
    return true;
}

void trade_server_t::deliver_report(const uint64_t ts_id, const order_result_t& result)
{
    if (split_parent_.count(ts_id) != 0)
    {
        on_split_leg_report(ts_id, result);
        return;
    }
    router_->route(result);
}

void trade_server_t::on_split_leg_report(const uint64_t leg_id, const order_result_t& result)
{
    const auto parent = split_parent_.find(leg_id);
    const uint64_t parent_id = parent->second;
    const auto found = split_orders_.find(parent_id);
    if (found == split_orders_.end())
    {
        split_parent_.erase(parent);
        PLOUTUS_LOGW("{} split leg report has no parent ts_id={} parent_ts_id={}", k_log_tag, leg_id, parent_id);
        return;
    }

    auto& split = found->second;
    const auto leg = std::find_if(split.legs.begin(), split.legs.end(),
        [leg_id](const split_leg_t& item) { return item.ts_id == leg_id; });
    if (leg == split.legs.end())
    {
        return;
    }

    const place_order_t& order = split.order;
    order_result_t report;
    report.set_local_id(parent_id);
    report.set_timestamp(result.timestamp());
    report.set_contract(order.contract());
    report.set_exchange_id(result.exchange_id());
    report.set_direction(order.direction());
    report.set_time_condition(order.time_condition());
    report.set_target_px(order.price());
    report.set_target_vo(order.volume());
    report.set_logical_id(order.logical_id());
    report.set_cancel_ready(true);

    if (result.status() == order_result_t::CANCEL_REJECTED)
    {
        // 子单拒撤：父单报拒撤，累计量用已报给策略的，让策略清掉撤单中标记
        report.set_status(order_result_t::CANCEL_REJECTED);
        report.set_done(false);
        report.set_filled_volume(split.reported_filled);
        report.set_cancel_volume(split.reported_canceled);
        report.set_remain_volume(order.volume() - split.reported_filled - split.reported_canceled);
        report.set_volume(0);
        report.set_cancel(0);
        router_->route(report);
        return;
    }

    // 本次成交价：有逐笔价用逐笔价，否则由该子单成交均价的变化反推
    double fill_price = result.price();
    if (result.volume() != 0 && !(std::isfinite(fill_price) && fill_price > 0.0))
    {
        const double notional_before = leg->avg_filled_px * static_cast<double>(leg->filled);
        const double notional_after = result.avg_filled_px() * static_cast<double>(result.filled_volume());
        fill_price = (notional_after - notional_before) / static_cast<double>(result.volume());
        if (!(std::isfinite(fill_price) && fill_price > 0.0))
        {
            fill_price = result.avg_filled_px();
        }
    }

    leg->filled = result.filled_volume();
    leg->canceled = result.cancel_volume();
    if (result.filled_volume() != 0)
    {
        leg->avg_filled_px = result.avg_filled_px();
    }

    if (result.done())
    {
        leg->done = true;
        leg->rejected = result.status() == order_result_t::REJECT;
        leg->reason = result.reason();
        split_parent_.erase(parent);
    }

    int64_t filled = 0;
    int64_t canceled = 0;
    double notional = 0.0;
    bool all_done = true;
    bool all_rejected = true;
    order_result_t::reject_reason_t reason = order_result_t::NO_ERROR;
    for (const auto& item : split.legs)
    {
        filled += item.filled;
        canceled += item.canceled;
        notional += item.avg_filled_px * static_cast<double>(item.filled);
        all_done = all_done && item.done;
        all_rejected = all_rejected && item.rejected;
        if (item.rejected && reason == order_result_t::NO_ERROR)
        {
            reason = item.reason;
        }
    }

    const int64_t filled_delta = filled - split.reported_filled;
    const int64_t canceled_delta = canceled - split.reported_canceled;
    if (!all_done)
    {
        // 子单被拒且还有别的子单在挂：撤单量并到下一条父单回报，子单全被拒时父单整单报 REJECT
        if (result.done() && leg->rejected)
        {
            return;
        }

        // 其余子单的 ACCEPT 不再重复报
        if (filled_delta == 0 && canceled_delta == 0 && split.reported)
        {
            return;
        }
        report.set_status(filled_delta == 0 && canceled_delta == 0 ? order_result_t::ACCEPT : order_result_t::PARTIAL);
    }
    else if (all_rejected && filled == 0)
    {
        report.set_status(order_result_t::REJECT);
        report.set_reason(reason);
    }
    else
    {
        report.set_status(filled == order.volume() ? order_result_t::FILLED : order_result_t::CANCEL);
    }

    report.set_done(all_done);
    report.set_filled_volume(filled);
    report.set_cancel_volume(canceled);
    report.set_remain_volume(order.volume() - filled - canceled);
    report.set_avg_filled_px(filled != 0 ? notional / static_cast<double>(filled) : 0.0);
    report.set_volume(filled_delta);
    report.set_cancel(canceled_delta);
    if (filled_delta != 0)
    {
        report.set_price(fill_price);
    }

    split.reported_filled = filled;
    split.reported_canceled = canceled;
    split.reported = true;
    if (all_done)
    {
        PLOUTUS_LOGI("{} split order done ts_id={} contract={} status={} filled={} canceled={} avg_filled_px={}",
            k_log_tag, parent_id, order.contract(), order_result_t::status_t_Name(report.status()), filled, canceled,
            report.avg_filled_px());
        split_orders_.erase(found);
    }
    router_->route(report);
}

std::optional<decision_t> trade_server_t::admit_order(const place_order_t& order, const uint64_t id,
                                                      const std::shared_ptr<receptor_i>& receptor)
{
    const ledger_view_t view = ledger_->view(order.contract());
    const order_context_t context{ order, view };
    const decision_t decision = rules_.check(context);

    const bool opening_before_snapshot = awaiting_position_snapshot_ && decision.open_volume(order.volume()) != 0;
    if (!decision.accept() || opening_before_snapshot)
    {
        const auto reason = decision.accept() ? order_result_t::POSITION_NOT_READY : decision.reason();
        log_reject(order, view, decision, reason);
        const order_result_t reject = make_reject_result(id, order, reason);
        receptor->recv(msg_t{ msg_t::ORD_STS, const_cast<order_result_t*>(&reject) });
        return std::nullopt;
    }
    return decision;
}
