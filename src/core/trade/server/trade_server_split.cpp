/*
 * 2026 Hvate
 * All rights reserved.
 *
 * trade_server_split.cpp — Ts 的反手拆单：每段发一笔子单，子单回报经 split_order_t 合成父单回报，撤父单撤所有子单。
 */
#include "trade_server_t.h"
#include "trade_server_internal.h"

#include "ploutus/log/logger_t.h"

using namespace ploutus::trade;
using namespace ploutus::trade::detail;
using namespace ploutus::protobuf;
using ploutus::i::receptor_i;

void trade_server_t::place_split_order(const uint64_t parent_id, const place_order_t& order, const decision_t& decision,
                                       const uint64_t now, const std::shared_ptr<receptor_i>& receptor,
                                       const std::shared_ptr<receptor_i>& owner)
{
    // 先登记所有子单再发：柜台同步回报时父单已在表里
    split_order_t split(parent_id, order, owner);
    std::vector<std::pair<uint64_t, place_order_t>> children;
    for (const auto& leg : decision.legs())
    {
        place_order_t child = order;
        child.set_volume(leg.volume);
        child.set_direction(leg.direction);
        const uint64_t child_id = next_order_id();
        track_order(child_id, child, decision_t(leg.direction), now, owner).parent_id = parent_id;
        split.add_leg(child_id, leg);
        children.emplace_back(child_id, std::move(child));
    }

    PLOUTUS_LOGI("{} order split ts_id={} contract={} volume={} price={} direction={} legs={}",
        tag_, parent_id, order.contract(), order.volume(), order.price(),
        place_order_t::direction_t_Name(order.direction()), split.describe_legs());

    orders_.add_split(std::move(split));
    router_->add(parent_id, receptor);
    for (auto& [child_id, child] : children)
    {
        // 前一笔子单的同步回报可能已经让这笔离开订单表，按单号重新找
        const auto* const context = orders_.find(child_id);
        if (context != nullptr)
        {
            msg_t request = { msg_t::PLC_ORD, &child };
            send_to_td(child_id, request, *context);
        }
    }
}

void trade_server_t::cancel_split_order(const split_order_t& split, const cancel_order_t& cancel)
{
    // 每笔子单按自己的状态撤：已结束、撤单在途的跳过，还没拿到柜台单号的先挂起
    for (const auto& leg : split.legs())
    {
        auto* const order = leg.done ? nullptr : orders_.find(leg.ts_id);
        if (order == nullptr || order->cancel_in_flight) continue;

        cancel_order_t child = cancel;
        child.set_local_id(leg.ts_id);
        child.set_exchange_id("");
        if (order_manager_t::prepare_cancel(*order, child) == order_manager_t::cancel_step_t::send) send_cancel(leg.ts_id, child, *order);
    }
}

void trade_server_t::deliver_report(const uint64_t ts_id, const uint64_t parent_id, const order_result_t& result)
{
    if (parent_id == 0)
    {
        router_->route(result);
        return;
    }

    auto* const split = orders_.find_split(parent_id);
    if (split == nullptr)
    {
        PLOUTUS_LOGW("{} split leg report has no parent ts_id={} parent_ts_id={}", tag_, ts_id, parent_id);
        return;
    }

    const auto report = split->on_leg_report(ts_id, result);
    if (!report) return;

    if (split->done())
    {
        PLOUTUS_LOGI("{} split order done ts_id={} contract={} status={} filled={} canceled={} avg_filled_px={}",
            tag_, parent_id, report->contract(), order_result_t::status_t_Name(report->status()),
            report->filled_volume(), report->cancel_volume(), report->avg_filled_px());
        orders_.remove_split(parent_id);   // split 随之失效
    }
    router_->route(*report);
}
