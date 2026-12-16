/*
 * 2026 Hvate
 * All rights reserved.
 *
 * order_manager_t.cpp — Ts 侧订单生命周期表的状态转移。
 */

#include "order_manager_t.h"

#include <utility>

namespace ploutus
{
    namespace trade
    {
        order_manager_t::order_state_t& order_manager_t::add(const uint64_t ts_id, order_state_t state)
        {
            return orders_.insert_or_assign(ts_id, std::move(state)).first->second;
        }

        std::vector<uint64_t> order_manager_t::ids() const
        {
            std::vector<uint64_t> ids;
            ids.reserve(orders_.size());
            for (const auto& entry : orders_)
            {
                ids.push_back(entry.first);
            }
            return ids;
        }

        order_manager_t::cancel_step_t order_manager_t::prepare_cancel(order_state_t& order, const cancel_order_t& cancel)
        {
            if (order.cancel_in_flight) return cancel_step_t::skip;

            if (!order.ready_to_cancel)
            {
                order.deferred_cancel = cancel;
                return cancel_step_t::deferred;
            }
            return cancel_step_t::send;
        }

        void order_manager_t::settle_pending(const uint64_t ts_id, const order_result_t& result)
        {
            const auto pending = pending_.find(ts_id);
            if (pending == pending_.end()) return;

            if (pending->second == pending_request_t::place || result.done() || result.status() == order_result_t::CANCEL_REJECTED) pending_.erase(pending);
        }

        uint64_t order_manager_t::complete(const uint64_t ts_id)
        {
            if (!suspects_.empty()) suspects_.erase(ts_id);

            const auto order = orders_.find(ts_id);
            if (order == orders_.end()) return 0;

            const uint64_t parent_id = order->second.parent_id;
            orders_.erase(order);
            return parent_id;
        }

        std::optional<cancel_order_t> order_manager_t::on_live_report(order_state_t& order, const bool cancel_ready,
                                                                      const order_result_t::status_t status)
        {
            order.ready_to_cancel = cancel_ready;
            if (status == order_result_t::CANCEL_REJECTED) order.cancel_in_flight = false;

            if (!order.ready_to_cancel || !order.deferred_cancel) return std::nullopt;

            std::optional<cancel_order_t> cancel = std::move(order.deferred_cancel);
            order.deferred_cancel.reset();
            return cancel;
        }

        bool order_manager_t::mark_suspect(const uint64_t ts_id, const order_result_t& report,
                                           const std::chrono::steady_clock::time_point now)
        {
            const auto [suspect, inserted] = suspects_.try_emplace(ts_id);
            if (inserted) suspect->second.since = now;
            suspect->second.last_report = report;
            return inserted;
        }

        std::optional<uint64_t> order_manager_t::first_after(const uint64_t last, const bool inclusive) const
        {
            std::optional<uint64_t> best;
            const auto pending = inclusive ? pending_.lower_bound(last) : pending_.upper_bound(last);
            if (pending != pending_.end()) best = pending->first;

            const auto suspect = inclusive ? suspects_.lower_bound(last) : suspects_.upper_bound(last);
            if (suspect != suspects_.end() && (!best || suspect->first < *best)) best = suspect->first;
            return best;
        }

        std::optional<uint64_t> order_manager_t::next_to_reconcile()
        {
            auto next = first_after(last_reconciled_id_, false);
            if (!next) next = first_after(0, true);

            if (next) last_reconciled_id_ = *next;
            return next;
        }

        void order_manager_t::add_split(split_order_t split)
        {
            const uint64_t parent_id = split.parent_id();
            splits_.emplace(parent_id, std::move(split));
        }
    } // namespace trade
} // namespace ploutus
