/*
 * 2026 Hvate
 * All rights reserved.
 *
 * trade_server_reconcile.cpp — Ts 对结果未知订单的核对：发单失败的请求和终态回报对不上的订单按 3 秒一笔轮询柜台，
 * 查不回来的留给人工 force_complete_order 结单。
 */
#include "trade_server_t.h"
#include "trade_server_internal.h"

#include "ploutus/log/logger_t.h"
#include "ploutus/interface/order_recovery_i.h"

#include <cmath>
#include <cstdlib>
#include <optional>

using namespace ploutus::trade;
using namespace ploutus::trade::detail;
using namespace ploutus::protobuf;

namespace
{
    const char* k_log_tag = "[trade_server]";
} // namespace

std::map<uint64_t, trade_server_t::pending_request_t> trade_server_t::pending_requests()
{
    return call_on_worker([this] { return pending_requests_; });
}

void trade_server_t::arm_reconciliation(const std::chrono::steady_clock::time_point when, const bool force)
{
    static const std::string timer = "reconcile";
    if (pending_requests_.empty() && suspect_orders_.empty())
    {
        actor_.cancel(timer);
        return;
    }

    if (force || !actor_.scheduled(timer))
    {
        actor_.schedule(timer, when, [this] { run_reconciliation(); });
    }
}

void trade_server_t::run_reconciliation()
{
    if (pending_requests_.empty() && suspect_orders_.empty()) return;

    // 每 3 秒查一笔
    next_reconciliation_ = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    reconcile_next_order();
    arm_reconciliation(next_reconciliation_);
}

void trade_server_t::reconcile_next_order()
{
    // 结果未知的请求和待核对订单一起轮询，按 Ts 单号轮转
    const auto first_after = [this](const uint64_t last, const bool inclusive) -> std::optional<uint64_t>
    {
        std::optional<uint64_t> best;
        const auto pending = inclusive ? pending_requests_.lower_bound(last) : pending_requests_.upper_bound(last);
        if (pending != pending_requests_.end()) best = pending->first;

        const auto suspect = inclusive ? suspect_orders_.lower_bound(last) : suspect_orders_.upper_bound(last);
        if (suspect != suspect_orders_.end() && (!best || suspect->first < *best)) best = suspect->first;
        return best;
    };

    auto next = first_after(last_reconciled_id_, false);
    if (!next) next = first_after(0, true);

    if (!next) return;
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
            alert(monitor::severity_t::critical, "order_unresolved", fmt::format("order still unresolved, check the counter and "
                "force_complete_order ts_id={} contract={} seconds={:.0f} attempts={}", *next, info.contract, info.seconds_unresolved,
                entry.attempts));
        }
    }

    if (!recovery) return;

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
    if (!std::isnan(avg_filled_px)) report.set_avg_filled_px(avg_filled_px);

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
        arm_reconciliation(now, true);
    }
    suspect->second.last_report = td_report;

    const bool can_query = dynamic_cast<i::order_recovery_i*>(td_adapter_.get()) != nullptr;
    PLOUTUS_LOGE("{} terminal report inconsistent with ledger, order and margin stay reserved until reconciled "
        "or force_complete_order ts_id={} contract={} status={} filled={} cancel={} remain={} known_filled={} "
        "known_cancel={} original={} reconcile={}",
        k_log_tag, ts_id, known.contract(), static_cast<int>(td_report.status()), td_report.filled_volume(),
        td_report.cancel_volume(), td_report.remain_volume(), known.filled_volume(), known.cancel_volume(),
        known.target_vo(), can_query ? "query" : "unsupported");
    if (inserted)
    {
        alert(monitor::severity_t::warning, "order_report_inconsistent", fmt::format("terminal report inconsistent with ledger, order "
            "kept until reconciled ts_id={} contract={} filled={} known_filled={} original={}", ts_id, known.contract(),
            td_report.filled_volume(), known.filled_volume(), known.target_vo()));
    }
}
