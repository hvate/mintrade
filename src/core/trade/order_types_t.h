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
        double  long_margin = 0;        // 多头持仓保证金金额
        double  short_margin = 0;       // 空头持仓保证金金额
        bool    long_margin_known = true;
        bool    short_margin_known = true;
        double  buying_value = 0;       // 多头在途开仓委托估值
        double  shorting_value = 0;     // 空头在途开仓委托估值
        double  margin_cost = 0;        // 本合约保证金占用
        bool    already_open = false;   // 本合约是否开仓
    };

    /* best_buy  是否存在剩余量 > 0 的未成交买单
     * best_sell 这些买单中的最高买价
     * has_buy   是否存在剩余量 < 0 的未成交卖单
     * has_sell  这些卖单中的最低卖价
     */
    struct self_trade_view_t
    {
        double best_buy  = 0.0;
        double best_sell = 0.0;
        bool   has_buy   = false;
        bool   has_sell  = false;
    };

    /* margin_budget     全局总保证金预算
     * total_margin_cost 所有合约当前保证金占用之和
     * margin_rate       本合约保证金率
     * multiplier        合约乘数，用于把价格×手数换算成金额
     */
    struct ledger_view_t
    {
        position_snapshot_t pos;
        double margin_budget = 0;
        double total_margin_cost = 0;
        self_trade_view_t self_trade;
        double margin_rate = -1;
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

    double contract_margin_cost(const position_snapshot_t& position, double rate, double multiplier);
    double estimate_margin(const ledger_view_t& view, const place_order_t& order);

    } // namespace trade
} // namespace ploutus

#endif
