/*
 * 2026 Hvate
 * All rights reserved.
 *
 * order_rules_t.cpp — 准入规则链实现
 */

#include "order_rules_t.h"

namespace ploutus
{
    namespace trade
    {
    order_rule_i::~order_rule_i() = default;


    decision_t price_limit_rule_t::check(const order_context_t& context, decision_state_t&) const
    {
        const double price = context.order.price();
        const ledger_view_t& view = context.ledger;
        const bool invalid_price = !std::isfinite(price) || price <= 0.0;
        const bool limits_disabled = view.min_price <= 0.0 || view.max_price <= 0.0
            || view.max_price < view.min_price;

        if (invalid_price || (!limits_disabled && (price < view.min_price || price > view.max_price)))
        {
            return { false, order_result_t::EXCEED_PRICE_LIMIT, place_order_t::OPEN };
        }
        return decision_t{};
    }


    decision_t max_size_rule_t::check(const order_context_t& context, decision_state_t& state) const
    {
        const position_snapshot_t& pos = context.ledger.pos;
        const int64_t volume = context.order.volume();
        // 最坏敞口：在途平仓不提前抵扣
        const int64_t long_exposure = pos.bought_yesterday + pos.bought + pos.buying;
        const int64_t short_exposure = pos.shorten_yesterday + pos.shorten + pos.shorting;

        if (context.ledger.max_size > 0 && state.direction == place_order_t::OPEN)
        {
            if (volume > 0 && long_exposure + volume > context.ledger.max_size)
            {
                return { false, order_result_t::EXCEED_MAX_POS, place_order_t::OPEN };
            }

            if (volume < 0 && -(short_exposure + volume) > context.ledger.max_size)
            {
                return { false, order_result_t::EXCEED_MAX_POS, place_order_t::OPEN };
            }
        }

        if (context.ledger.max_net_size > 0)
        {
            // 对侧在途订单可能一手不成交，不能提前抵扣本侧敞口。
            const int64_t net_position = pos.bought_yesterday + pos.bought + pos.shorten_yesterday + pos.shorten;
            const int64_t maximum_net = net_position + pos.buying + pos.covering + pos.covering_yesterday;
            const int64_t minimum_net = net_position + pos.shorting + pos.selling + pos.selling_yesterday;
            if ((volume > 0 && maximum_net + volume > context.ledger.max_net_size)
                || (volume < 0 && minimum_net + volume < -context.ledger.max_net_size))
            {
                return { false, order_result_t::EXCEED_MAX_POS, place_order_t::OPEN };
            }
        }
        return decision_t{};
    }


    decision_t direction_rule_t::check(const order_context_t& context, decision_state_t& state) const
    {
        const ledger_view_t& view      = context.ledger;
        const position_snapshot_t& pos = view.pos;
        const int64_t volume           = context.order.volume();
        const auto origin              = context.order.direction();

        state.direction = place_order_t::OPEN;
        if (volume == 0)
        {
            return { false, order_result_t::POSITION_MISMATCH, origin };
        }

        bool has_tdpos = false;
        bool has_ydpos = false;
        if (volume > 0)
        {
            has_tdpos = view.allow_close_today && (pos.shorten + pos.covering + volume <= 0);
            has_ydpos = (pos.shorten_yesterday + pos.covering_yesterday + volume) <= 0;
        }
        else
        {
            has_tdpos = view.allow_close_today && (pos.bought + pos.selling + volume >= 0);
            has_ydpos = (pos.bought_yesterday + pos.selling_yesterday + volume) >= 0;
        }

        if (origin != place_order_t::OPEN)
        {
            if (has_ydpos && (origin == place_order_t::CLOSE || origin == place_order_t::CLOSE_YESTERDAY))
            {
                state.direction = place_order_t::CLOSE_YESTERDAY;
                return decision_t{};
            }

            if (has_tdpos && (origin == place_order_t::CLOSE || origin == place_order_t::CLOSE_TODAY))
            {
                state.direction = place_order_t::CLOSE_TODAY;
                return decision_t{};
            }
            return { false, order_result_t::POSITION_MISMATCH, origin };
        }

        if (view.close_policy == close_policy_t::as_requested)
        {
            return decision_t{};
        }

        const auto close_yesterday_first = [&]
        {
            if (has_ydpos)
            {
                state.direction = place_order_t::CLOSE_YESTERDAY;
            }
            else if (has_tdpos)
            {
                state.direction = place_order_t::CLOSE_TODAY;
            }
        };
        const auto close_today_first = [&]
        {
            if (has_tdpos)
            {
                state.direction = place_order_t::CLOSE_TODAY;
            }
            else if (has_ydpos)
            {
                state.direction = place_order_t::CLOSE_YESTERDAY;
            }
        };

        const double margin = estimate_margin(view, context.order);
        const bool margin_short = !std::isfinite(margin) || margin > view.margin_budget;
        switch (view.close_policy)
        {
            case close_policy_t::margin_short_yesterday_first:
                if (margin_short)
                {
                    close_yesterday_first();
                }
                break;

            case close_policy_t::margin_short_today_first:
                if (margin_short)
                {
                    close_today_first();
                }
                break;

            case close_policy_t::close_yesterday_first:
                if (margin_short)
                {
                    close_yesterday_first();
                }
                else if (has_ydpos && !pos.already_open)
                {
                    state.direction = place_order_t::CLOSE_YESTERDAY;
                }
                break;

            case close_policy_t::close_today_first:
                if (margin_short)
                {
                    close_today_first();
                }
                else if (has_tdpos)
                {
                    state.direction = place_order_t::CLOSE_TODAY;
                }
                break;

            case close_policy_t::as_requested:
                break;
        }
        return decision_t{};
    }


    decision_t margin_rule_t::check(const order_context_t& context, decision_state_t& state) const
    {
        // 当前语义：只有开仓才做保证金检查
        if (state.direction != place_order_t::OPEN)
        {
            return decision_t{};
        }
        const double margin = estimate_margin(context.ledger, context.order);
        if (std::isfinite(margin) && margin <= context.ledger.margin_budget)
        {
            return decision_t{};
        }
        return { false, order_result_t::EXCEED_MARGIN, place_order_t::OPEN };
    }


    decision_t self_trade_rule_t::check(const order_context_t& context, decision_state_t&) const
    {
        const ledger_view_t& view = context.ledger;
        const self_trade_view_t& self_trade = view.self_trade;
        const double   price = context.order.price();
        const int64_t volume = context.order.volume();
        if (volume > 0 && self_trade.has_sell && price >= self_trade.best_sell)
        {
            return { false, order_result_t::SELF_TRADE, place_order_t::OPEN };
        }

        if (volume < 0 && self_trade.has_buy && price <= self_trade.best_buy)
        {
            return { false, order_result_t::SELF_TRADE, place_order_t::OPEN };
        }
        return decision_t{};
    }


    void rule_chain_t::add(std::unique_ptr<order_rule_i> rule)
    {
        rules_.push_back(std::move(rule));
    }


    decision_t rule_chain_t::check(const order_context_t& context) const
    {
        decision_state_t state;
        for (const auto& rule : rules_)
        {
            const decision_t decision = rule->check(context, state);
            if (!decision.accept())
            {
                return decision;
            }
        }
        return decision_t(state.direction);
    }
    } // namespace trade
} // namespace ploutus
