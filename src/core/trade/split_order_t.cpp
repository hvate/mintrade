/*
 * 2026 Hvate
 * All rights reserved.
 *
 * split_order_t.cpp — 反手拆单父单的回报汇总。
 */

#include "split_order_t.h"

#include <cmath>
#include <utility>
#include <algorithm>

namespace ploutus
{
    namespace trade
    {
        namespace
        {
            bool valid_price(const double price)
            {
                return std::isfinite(price) && price > 0.0;
            }
        } // namespace

        split_order_t::split_order_t(const uint64_t parent_id, place_order_t order, std::weak_ptr<i::receptor_i> owner)
          : parent_id_(parent_id), order_(std::move(order)), owner_(std::move(owner))
        {
        }

        void split_order_t::add_leg(const uint64_t ts_id, const order_leg_t& leg)
        {
            leg_t state;
            state.ts_id = ts_id;
            state.direction = leg.direction;
            state.volume = leg.volume;
            legs_.push_back(state);
        }

        bool split_order_t::owned_by(const std::shared_ptr<i::receptor_i>& owner) const
        {
            return owner && owner_.lock() == owner;
        }

        bool split_order_t::done() const
        {
            return std::all_of(legs_.begin(), legs_.end(), [](const leg_t& leg) { return leg.done; });
        }

        std::string split_order_t::describe_legs() const
        {
            std::string text;
            for (const auto& leg : legs_)
            {
                text += (text.empty() ? "" : ",") + place_order_t::direction_t_Name(leg.direction) + ":"
                    + std::to_string(leg.volume) + ":" + std::to_string(leg.ts_id);
            }
            return text;
        }

        order_result_t split_order_t::report_header(const order_result_t& leg_report) const
        {
            order_result_t report;
            report.set_local_id(parent_id_);
            report.set_timestamp(leg_report.timestamp());
            report.set_contract(order_.contract());
            report.set_exchange_id(leg_report.exchange_id());
            report.set_direction(order_.direction());
            report.set_time_condition(order_.time_condition());
            report.set_target_px(order_.price());
            report.set_target_vo(order_.volume());
            report.set_logical_id(order_.logical_id());
            report.set_cancel_ready(true);
            return report;
        }

        double split_order_t::fill_price(const leg_t& leg, const order_result_t& result)
        {
            if (result.volume() == 0 || valid_price(result.price()))
            {
                return result.price();
            }

            const double notional_before = leg.avg_filled_px * static_cast<double>(leg.filled);
            const double notional_after = result.avg_filled_px() * static_cast<double>(result.filled_volume());
            const double derived = (notional_after - notional_before) / static_cast<double>(result.volume());
            return valid_price(derived) ? derived : result.avg_filled_px();
        }

        std::optional<order_result_t> split_order_t::on_leg_report(const uint64_t leg_id, const order_result_t& result)
        {
            const auto leg = std::find_if(legs_.begin(), legs_.end(), [leg_id](const leg_t& item) { return item.ts_id == leg_id; });
            if (leg == legs_.end())
            {
                return std::nullopt;
            }

            order_result_t report = report_header(result);
            if (result.status() == order_result_t::CANCEL_REJECTED)
            {
                // 让策略清掉撤单中标记；累计量不变
                report.set_status(order_result_t::CANCEL_REJECTED);
                report.set_done(false);
                report.set_filled_volume(reported_filled_);
                report.set_cancel_volume(reported_canceled_);
                report.set_remain_volume(order_.volume() - reported_filled_ - reported_canceled_);
                report.set_volume(0);
                report.set_cancel(0);
                return report;
            }

            const double price = fill_price(*leg, result);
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
            }

            int64_t filled = 0;
            int64_t canceled = 0;
            double notional = 0.0;
            bool all_rejected = true;
            order_result_t::reject_reason_t reason = order_result_t::NO_ERROR;
            for (const auto& item : legs_)
            {
                filled += item.filled;
                canceled += item.canceled;
                notional += item.avg_filled_px * static_cast<double>(item.filled);
                all_rejected = all_rejected && item.rejected;
                if (item.rejected && reason == order_result_t::NO_ERROR)
                {
                    reason = item.reason;
                }
            }

            const bool all_done = done();
            const int64_t filled_delta = filled - reported_filled_;
            const int64_t canceled_delta = canceled - reported_canceled_;
            if (!all_done)
            {
                // 子单被拒、别的子单还挂着：撤单量并进下一条父单回报
                if (result.done() && leg->rejected)
                {
                    return std::nullopt;
                }

                const bool changed = filled_delta != 0 || canceled_delta != 0;
                if (!changed && reported_)
                {
                    return std::nullopt;
                }
                report.set_status(changed ? order_result_t::PARTIAL : order_result_t::ACCEPT);
            }
            else if (all_rejected && filled == 0)
            {
                report.set_status(order_result_t::REJECT);
                report.set_reason(reason);
            }
            else
            {
                report.set_status(filled == order_.volume() ? order_result_t::FILLED : order_result_t::CANCEL);
            }

            report.set_done(all_done);
            report.set_filled_volume(filled);
            report.set_cancel_volume(canceled);
            report.set_remain_volume(order_.volume() - filled - canceled);
            report.set_avg_filled_px(filled != 0 ? notional / static_cast<double>(filled) : 0.0);
            report.set_volume(filled_delta);
            report.set_cancel(canceled_delta);
            if (filled_delta != 0)
            {
                report.set_price(price);
            }

            reported_filled_ = filled;
            reported_canceled_ = canceled;
            reported_ = true;
            return report;
        }
    } // namespace trade
} // namespace ploutus
