/*
 * 2026 Hvate
 * All rights reserved.
 *
 * order_types_t.h — Ts 准入决策的只读类型与保证金估算。
 */
#ifndef __PLOUTUS_OMS_ORDER_TYPES_T__
#define __PLOUTUS_OMS_ORDER_TYPES_T__

#include "protobuf/order_t.pb.h"

#include <cstdint>

namespace ploutus
{
    namespace trade
    {
    using ploutus::protobuf::place_order_t;
    using ploutus::protobuf::order_result_t;

    /* ---------------- 决策与只读上下文 ---------------- */

    struct decision_t
    {
        public:
            decision_t();
            explicit decision_t(const place_order_t::direction_t direction);

            decision_t(const bool accept, const order_result_t::reject_reason_t reason, const place_order_t::direction_t direction);

            bool accept() const;

            order_result_t::reject_reason_t reason() const;

            place_order_t::direction_t direction() const;

        private:
            bool accept_ = true;
            place_order_t::direction_t direction_ = place_order_t::OPEN;
            order_result_t::reject_reason_t reason_ = order_result_t::NO_ERROR;
    };

    /* 多头 / 买方向（+）
     * 空头 / 卖方向（−）
     */
    struct position_snapshot_t
    {
        int64_t bought_yesterday = 0;   // 昨仓多头 
        int64_t shorten_yesterday = 0;  // 昨仓空头
        int64_t bought = 0;             // 今仓多头
        int64_t shorten = 0;            // 今仓空头
        int64_t buying = 0;             // 买入开仓在途
        int64_t shorting = 0;           // 卖出开仓在途
        int64_t selling_yesterday = 0;  // 卖出平昨多在途
        int64_t covering_yesterday = 0; // 买入平昨空在途
        int64_t selling = 0;            // 卖出平今多在途
        int64_t covering = 0;           // 买入平今空在途
        double  margin_price = 0;       // 保证金估算单价
        double  margin_cost = 0;        // 本合约保证金占用
        bool    already_open = false;   // 本合约是否开仓
    };

    struct self_trade_view_t
    {
        double best_buy = 0.0;
        double best_sell = 0.0;
        bool   has_buy = false;
        bool   has_sell = false;
    };

    struct ledger_view_t
    {
        position_snapshot_t pos;
        // 本系统允许使用的总保证金预算；准入时与预计占用保证金比较。
        double margin_budget = 0;
        double total_margin_cost = 0;
        self_trade_view_t self_trade;
        double margin_rate = 0;
        double multiplier = 1;
        int    max_size = 0;
        int    max_net_size = 0;
        double min_price = 0;
        double max_price = 0;
        int    close_order = 0;
        bool   allow_close_today = true;
    };

    struct order_context_t
    {
        const place_order_t& order;
        const ledger_view_t& ledger;
    };

    /* 由 direction_rule_t 写入，margin_rule_t 读取；规则链按声明顺序执行 */
    struct decision_state_t
    {
        place_order_t::direction_t direction = place_order_t::OPEN;
    };

    struct margin_estimate_t
    {
        double total_cost = 0;
        bool   hedged = false;
    };

    margin_estimate_t estimate_margin(const ledger_view_t& view, const place_order_t& order);

    } // namespace trade
} // namespace ploutus

#endif
