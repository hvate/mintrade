/*
 * 2026 Hvate
 * All rights reserved.
 *
 * order_types_t.cpp — decision_t 构造与保证金估算实现
 */

#include "order_types_t.h"

#include <cmath>
#include <limits>
#include <utility>
#include <algorithm>

namespace ploutus
{
    namespace trade
    {
    decision_t::decision_t() = default;


    decision_t::decision_t(const place_order_t::direction_t direction)
      : direction_(direction)
    {
    }


    decision_t::decision_t(const place_order_t::direction_t direction, std::vector<order_leg_t> legs)
      : direction_(direction), legs_(std::move(legs))
    {
    }


    decision_t::decision_t(const bool accept, const order_result_t::reject_reason_t reason, const place_order_t::direction_t direction, std::vector<order_leg_t> legs)
      : accept_(accept), direction_(direction), reason_(reason), legs_(std::move(legs))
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


    const std::vector<order_leg_t>& decision_t::legs() const
    {
        return legs_;
    }


    int64_t decision_t::open_volume(const int64_t volume) const
    {
        return trade::open_volume(legs_, direction_, volume);
    }


    int64_t open_volume(const std::vector<order_leg_t>& legs, const place_order_t::direction_t direction, const int64_t volume)
    {
        if (legs.empty())
        {
            return direction == place_order_t::OPEN ? volume : 0;
        }

        int64_t opening = 0;
        for (const auto& leg : legs)
        {
            if (leg.direction == place_order_t::OPEN)
            {
                opening += leg.volume;
            }
        }
        return opening;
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
        return estimate_margin(view, order.price(), order.volume());
    }

    double estimate_margin(const ledger_view_t& view, const double price, const int64_t volume)
    {
        auto projected = view.pos;
        reserve_order(projected, place_order_t::OPEN, price, volume);
        if (!std::isfinite(view.total_margin_cost))
        {
            return view.total_margin_cost;
        }
        return view.total_margin_cost - view.pos.margin_cost
            + contract_margin_cost(projected, view.margin_rate, view.multiplier);
    }

    void reserve_order(position_snapshot_t& position, const place_order_t::direction_t direction, const double price, const int64_t volume)
    {
        const bool buy = volume > 0;
        switch (direction)
        {
            case place_order_t::OPEN:
            {
                const double value = price * static_cast<double>(volume);
                (buy ? position.buying : position.shorting) += volume;
                (buy ? position.buying_value : position.shorting_value) += buy ? value : -value;
                break;
            }

            case place_order_t::CLOSE_TODAY:
                (buy ? position.covering : position.selling) += volume;
                break;

            case place_order_t::CLOSE_YESTERDAY:
                (buy ? position.covering_yesterday : position.selling_yesterday) += volume;
                break;

            default:
                break;
        }
    }
    } // namespace trade
} // namespace ploutus
