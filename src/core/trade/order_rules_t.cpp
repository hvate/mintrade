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
        if (price <= 0.0 || view.min_price <= 0.0 || view.max_price <= 0.0 || view.max_price < view.min_price)
        {
            return decision_t{};
        }

        if (!std::isfinite(price) || price < view.min_price || price > view.max_price)
        {
            return { false, order_result_t::EXCEED_PRICE_LIMIT, place_order_t::OPEN };
        }
        return decision_t{};
    }


    decision_t max_size_rule_t::check(const order_context_t& context, decision_state_t&) const
    {
        const position_snapshot_t& pos = context.ledger.pos;
        const int64_t volume = context.order.volume();
        // 最坏敞口：在途平仓不提前抵扣
        const int64_t long_exposure = pos.bought_yesterday + pos.bought + pos.buying;
        const int64_t short_exposure = pos.shorten_yesterday + pos.shorten + pos.shorting;

        if (context.ledger.max_size > 0)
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
            const int64_t net_after = long_exposure + short_exposure + volume;
            if (std::abs(net_after) > context.ledger.max_net_size)
            {
                return { false, order_result_t::EXCEED_MAX_POS, place_order_t::OPEN };
            }
        }
        return decision_t{};
    }


    decision_t direction_rule_t::check(const order_context_t& context, decision_state_t& state) const
    {
        const ledger_view_t& view = context.ledger;
        const position_snapshot_t& pos = view.pos;
        const int64_t volume = context.order.volume();
        const auto origin = context.order.direction();

        state.direction = place_order_t::OPEN;
        if (view.close_order == 10)
        {
            state.direction = origin;
            return decision_t{};
        }

        if (volume == 0)
        {
            return decision_t{};
        }

        bool has_tdpos = false;
        bool has_ydpos = false;
        if (volume > 0)
        {
            has_tdpos = view.allow_close_today && pos.shorten + pos.covering + volume <= 0;
            has_ydpos = pos.shorten_yesterday + pos.covering_yesterday + volume <= 0;
        }
        else
        {
            has_tdpos = view.allow_close_today && pos.bought + pos.selling + volume >= 0;
            has_ydpos = pos.bought_yesterday + pos.selling_yesterday + volume >= 0;
        }

        const margin_estimate_t margin = estimate_margin(view, context.order);
        const bool margin_ok = margin.hedged || margin.total_cost <= view.margin_budget;

        if (!margin_ok)
        {
            if (view.close_order == 0 || view.close_order == 2)
            {
                if (has_ydpos) 
                    state.direction = place_order_t::CLOSE_YESTERDAY;
                else if (has_tdpos) 
                    state.direction = place_order_t::CLOSE_TODAY;
            }
            else if (view.close_order == 1 || view.close_order == 3)
            {
                if (has_tdpos) 
                    state.direction = place_order_t::CLOSE_TODAY;
                else if (has_ydpos) 
                    state.direction = place_order_t::CLOSE_YESTERDAY;
            }
        }
        else
        {
            if (view.close_order == 2 && has_ydpos && !pos.already_open)
            {
                state.direction = place_order_t::CLOSE_YESTERDAY;
            }
            else if (view.close_order == 3 && has_tdpos)
            {
                state.direction = place_order_t::CLOSE_TODAY;
            }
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
        const margin_estimate_t margin = estimate_margin(context.ledger, context.order);
        if (margin.hedged || margin.total_cost <= context.ledger.margin_budget)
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
