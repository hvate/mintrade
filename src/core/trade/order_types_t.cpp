/*
 * 2026 Hvate
 * All rights reserved.
 *
 * order_types_t.cpp — decision_t 构造与保证金估算实现
 */

#include "order_types_t.h"

#include <algorithm>
#include <cstdlib>

namespace ploutus
{
    namespace trade
    {
    decision_t::decision_t() = default;


    decision_t::decision_t(const place_order_t::direction_t direction)
      : direction_(direction)
    {
    }


    decision_t::decision_t(const bool accept, const order_result_t::reject_reason_t reason, const place_order_t::direction_t direction)
      : accept_(accept), direction_(direction), reason_(reason)
    {
    }


    bool decision_t::accept() const
    {
        return accept_;
    }


    order_result_t::reject_reason_t decision_t::reason() const
    {
        return reason_;
    }


    place_order_t::direction_t decision_t::direction() const
    {
        return direction_;
    }


    margin_estimate_t estimate_margin(const ledger_view_t& view, const place_order_t& order)
    {
        const position_snapshot_t& pos = view.pos;
        const int64_t volume = order.volume();
        const int64_t buy = pos.bought_yesterday + pos.bought + pos.buying;
        const int64_t short_side = std::abs(pos.shorten_yesterday + pos.shorten + pos.shorting);
        const int64_t projected_buy = buy + std::max<int64_t>(volume, 0);
        const int64_t projected_short = short_side + std::max<int64_t>(-volume, 0);
        const int64_t projected_exposure = std::max(projected_buy, projected_short);
        const double  projected_cost = view.margin_rate * static_cast<double>(projected_exposure) * order.price() * view.multiplier;
        const double  other_cost = std::max(0.0, view.total_margin_cost - pos.margin_cost);

        margin_estimate_t result;
        result.total_cost = other_cost + projected_cost;
        result.hedged = (volume < 0 && buy >= projected_short) || (volume > 0 && projected_buy <= short_side);
        return result;
    }
    } // namespace trade
} // namespace ploutus
