/*
 * 2026 Hvate
 * All rights reserved.
 *
 * order_rules_t.h — Ts 准入规则链，check 只读、不改订单与账本。
 */
#ifndef __PLOUTUS_OMS_ORDER_RULES_T__
#define __PLOUTUS_OMS_ORDER_RULES_T__


#include "conf/conf_t.h"
#include "order_types_t.h"
#include "protobuf/msg_t.h"
#include "protobuf/order_t.pb.h"
#include "protobuf/query_t.pb.h"
#include "ploutus/utils/risk_parser_t.h"
#include "ploutus/interface/receptor_i.h"
#include "ploutus/utils/symbol_parser_t.h"

#include <map>
#include <cmath>
#include <mutex>
#include <vector>
#include <memory>
#include <string>
#include <cstdlib>
#include <utility>
#include <algorithm>

namespace ploutus
{
    namespace trade
    {
    using ploutus::conf::conf_t;
    using ploutus::i::receptor_i;
    using ploutus::protobuf::msg_t;
    using ploutus::utils::risk_parser_t;
    using ploutus::utils::symbol_parser_t;
    using ploutus::protobuf::place_order_t;
    using ploutus::protobuf::order_result_t;
    using ploutus::protobuf::query_position_t;
    using ploutus::protobuf::query_customercapital_t;

    /* ---------------- 纯规则 ---------------- */

    class order_rule_i
    {
        public:
            virtual ~order_rule_i();
            virtual decision_t check(const order_context_t& context, decision_state_t& state) const = 0;
    };

    class price_limit_rule_t final : public order_rule_i
    {
        public:
            decision_t check(const order_context_t& context, decision_state_t&) const override;
    };

    class max_size_rule_t final : public order_rule_i
    {
        public:
            decision_t check(const order_context_t& context, decision_state_t&) const override;
    };

    class direction_rule_t final : public order_rule_i
    {
        public:
            decision_t check(const order_context_t& context, decision_state_t& state) const override;
    };

    class margin_rule_t final : public order_rule_i
    {
        public:
            decision_t check(const order_context_t& context, decision_state_t& state) const override;
    };

    class self_trade_rule_t final : public order_rule_i
    {
        public:
            decision_t check(const order_context_t& context, decision_state_t&) const override;
    };

    class rule_chain_t final
    {
        public:
            void add(std::unique_ptr<order_rule_i> rule);

            decision_t check(const order_context_t& context) const;

        private:
            std::vector<std::unique_ptr<order_rule_i>> rules_;
    };

    } // namespace trade
} // namespace ploutus

#endif
