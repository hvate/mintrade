/*
 * 2026 Hvate
 * All rights reserved.
 *
 * order_rules_t.cpp — 准入规则链实现
 */

#include "order_rules_t.h"

#include <array>
#include <cmath>
#include <cstdlib>
#include <algorithm>

namespace ploutus
{
    namespace trade
    {
    namespace
    {
        // 反向持仓的可平手数（不带符号）：持仓扣掉在途平仓；不允许平今时今仓为 0
        struct closable_t
        {
            int64_t today = 0;
            int64_t yesterday = 0;

            int64_t of(const place_order_t::direction_t bucket) const
            {
                return bucket == place_order_t::CLOSE_TODAY ? today : yesterday;
            }
        };

        closable_t closable_lots(const ledger_view_t& view, const bool buying)
        {
            const position_snapshot_t& pos = view.pos;
            closable_t closable;
            if (buying)
            {
                closable.today = view.allow_close_today ? -(pos.shorten + pos.covering) : 0;
                closable.yesterday = -(pos.shorten_yesterday + pos.covering_yesterday);
            }
            else
            {
                closable.today = view.allow_close_today ? pos.bought + pos.selling : 0;
                closable.yesterday = pos.bought_yesterday + pos.selling_yesterday;
            }
            closable.today = std::max<int64_t>(closable.today, 0);
            closable.yesterday = std::max<int64_t>(closable.yesterday, 0);
            return closable;
        }

        // 开仓单先平哪些方向（按顺序，最多两个）；空表示整笔开仓
        struct close_order_t
        {
            std::array<place_order_t::direction_t, 2> buckets{};
            std::size_t size = 0;

            void add(const place_order_t::direction_t bucket) { buckets[size++] = bucket; }
            const place_order_t::direction_t* begin() const { return buckets.data(); }
            const place_order_t::direction_t* end() const { return buckets.data() + size; }
        };

        close_order_t close_order(const close_policy_t policy, const bool margin_short, const bool already_open)
        {
            constexpr auto yesterday = place_order_t::CLOSE_YESTERDAY;
            constexpr auto today = place_order_t::CLOSE_TODAY;
            close_order_t order;
            switch (policy)
            {
                case close_policy_t::margin_short_yesterday_first:
                case close_policy_t::close_yesterday_first:
                    if (margin_short)
                    {
                        order.add(yesterday);
                        order.add(today);
                    }
                    else if (policy == close_policy_t::close_yesterday_first && !already_open)
                    {
                        order.add(yesterday);
                    }
                    break;

                case close_policy_t::margin_short_today_first:
                case close_policy_t::close_today_first:
                    if (margin_short)
                    {
                        order.add(today);
                        order.add(yesterday);
                    }
                    else if (policy == close_policy_t::close_today_first)
                    {
                        order.add(today);
                    }
                    break;

                case close_policy_t::as_requested:
                    break;
            }
            return order;
        }

        // 显式平仓：昨仓或今仓能平完整笔就整笔平；CLOSE 两边各自不够但合起来够时拆成先平昨、再平今
        decision_t decide_close(const place_order_t::direction_t origin, const int64_t lots, const int64_t sign,
                                const closable_t& closable, decision_state_t& state)
        {
            const bool any_close = origin == place_order_t::CLOSE;
            if (lots <= closable.yesterday && (any_close || origin == place_order_t::CLOSE_YESTERDAY))
            {
                state.direction = place_order_t::CLOSE_YESTERDAY;
                return decision_t{};
            }

            if (lots <= closable.today && (any_close || origin == place_order_t::CLOSE_TODAY))
            {
                state.direction = place_order_t::CLOSE_TODAY;
                return decision_t{};
            }

            if (any_close && lots <= closable.yesterday + closable.today)
            {
                state.direction = place_order_t::CLOSE;
                state.legs.push_back({ place_order_t::CLOSE_YESTERDAY, closable.yesterday * sign });
                state.legs.push_back({ place_order_t::CLOSE_TODAY, (lots - closable.yesterday) * sign });
                return decision_t{};
            }
            return { false, order_result_t::POSITION_MISMATCH, origin };
        }

        /**
         * 开仓单遇反向持仓：按顺序有一个方向平得完整笔就整笔平（不拆）；
         * 都平不完时按顺序平完各方向、剩下的开仓（反手拆单），刚好平完时没有开仓段、方向记为 CLOSE。
         * 一手都平不了时保持整笔开仓。
         */
        void decide_reversal(const close_order_t& order, const int64_t lots, const int64_t sign, const closable_t& closable,
                             decision_state_t& state)
        {
            for (const auto bucket : order)
            {
                if (lots <= closable.of(bucket))
                {
                    state.direction = bucket;
                    return;
                }
            }

            int64_t remaining = lots;
            for (const auto bucket : order)
            {
                const int64_t closing = std::min(closable.of(bucket), remaining);
                if (closing > 0)
                {
                    state.legs.push_back({ bucket, closing * sign });
                    remaining -= closing;
                }
            }

            if (state.legs.empty())
            {
                return;
            }

            if (remaining > 0)
            {
                state.legs.push_back({ place_order_t::OPEN, remaining * sign });
            }
            else
            {
                state.direction = place_order_t::CLOSE;
            }
        }
    } // namespace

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
        // 单边持仓上限只看开仓部分（反手拆单时是开仓那一段）
        const int64_t opening = open_volume(state.legs, state.direction, volume);

        if (context.ledger.max_size > 0 && opening != 0)
        {
            if (opening > 0 && long_exposure + opening > context.ledger.max_size)
            {
                return { false, order_result_t::EXCEED_MAX_POS, place_order_t::OPEN };
            }

            if (opening < 0 && -(short_exposure + opening) > context.ledger.max_size)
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
        const ledger_view_t& view = context.ledger;
        const int64_t volume      = context.order.volume();
        const auto origin         = context.order.direction();

        state.direction = place_order_t::OPEN;
        state.legs.clear();
        if (volume == 0)
        {
            return { false, order_result_t::POSITION_MISMATCH, origin };
        }

        const int64_t lots = std::llabs(volume);
        const int64_t sign = volume > 0 ? 1 : -1;
        const closable_t closable = closable_lots(view, volume > 0);
        if (origin != place_order_t::OPEN)
        {
            return decide_close(origin, lots, sign, closable, state);
        }

        if (view.close_policy == close_policy_t::as_requested)
        {
            return decision_t{};
        }

        const double margin = estimate_margin(view, context.order);
        const bool margin_short = !std::isfinite(margin) || margin > view.margin_budget;
        decide_reversal(close_order(view.close_policy, margin_short, view.pos.already_open), lots, sign, closable, state);
        return decision_t{};
    }


    decision_t margin_rule_t::check(const order_context_t& context, decision_state_t& state) const
    {
        // 只有开仓部分要保证金（反手拆单时是开仓那一段）
        const int64_t opening = open_volume(state.legs, state.direction, context.order.volume());
        if (opening == 0)
        {
            return decision_t{};
        }
        const double margin = estimate_margin(context.ledger, context.order.price(), opening);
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
                return decision_t(false, decision.reason(), decision.direction(), std::move(state.legs));
            }
        }
        return decision_t(state.direction, std::move(state.legs));
    }
    } // namespace trade
} // namespace ploutus
