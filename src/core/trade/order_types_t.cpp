/*
 * 2026 Hvate
 * All rights reserved.
 *
 * order_types_t.cpp — decision_t 构造与保证金估算实现
 */

#include "order_types_t.h"

#include <algorithm>
#include <cmath>
#include <limits>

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


    double contract_margin_cost(const position_snapshot_t& position, double rate, double multiplier)
    {
        if (position.bought_yesterday == 0 && position.bought == 0 && position.buying == 0
            && position.shorten_yesterday == 0 && position.shorten == 0 && position.shorting == 0)
        {
            return 0.0;
        }

        if (!position.long_margin_known || !position.short_margin_known
            || !std::isfinite(position.long_margin) || !std::isfinite(position.short_margin))
        {
            return std::numeric_limits<double>::infinity();
        }

        if (position.buying == 0 && position.shorting == 0)
        {
            return std::max(position.long_margin, position.short_margin);
        }

        if (!std::isfinite(rate) || rate < 0.0 || !std::isfinite(multiplier) || multiplier <= 0.0)
        {
            return std::numeric_limits<double>::infinity();
        }

        return std::max(position.long_margin + position.buying_value * rate * multiplier,
                        position.short_margin + position.shorting_value * rate * multiplier);
    }

    double estimate_margin(const ledger_view_t& view, const place_order_t& order)
    {
        auto projected = view.pos;
        const auto volume = order.volume();
        if (volume > 0)
        {
            projected.buying += volume;
            projected.buying_value += order.price() * static_cast<double>(volume);
        }
        else
        {
            projected.shorting += volume;
            projected.shorting_value -= order.price() * static_cast<double>(volume);
        }

        if (!std::isfinite(view.total_margin_cost))
        {
            return view.total_margin_cost;
        }
        return view.total_margin_cost - view.pos.margin_cost
            + contract_margin_cost(projected, view.margin_rate, view.multiplier);
    }
    } // namespace trade
} // namespace ploutus
