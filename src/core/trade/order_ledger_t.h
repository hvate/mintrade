/*
 * 2026 Hvate
 * All rights reserved.
 *
 * order_ledger_t.h — Ts 唯一账本：持仓快照、在途订单与原子清算。
 */
#ifndef __PLOUTUS_OMS_ORDER_LEDGER_T__
#define __PLOUTUS_OMS_ORDER_LEDGER_T__

#include "order_types_t.h"

#include "conf/conf_t.h"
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
#include <optional>
#include <string>
#include <cstdint>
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

    /* ---------------- 唯一账本 ---------------- */

    struct strategy_position_state_t
    {
        int64_t volume = 0;
        double  avg_filled_price = NAN;
    };

    struct inflight_order_t
    {
        uint64_t strategy_id = 0;    // 本地单号
        uint64_t td_id = 0;          // 柜台单号
        uint64_t owner_id = 0;       // 下单receptor的稳定编号
        std::string contract;        // 合约代码
        place_order_t::direction_t direction = place_order_t::OPEN; // 下单方向（规则链决策后的）
        int64_t original_volume = 0;     // 准入时的原始手数，带符号（买正卖负）
        double  last_known_avg_px = 0.0; // 上次已知成交均价
        place_order_t place_order;       // 下单请求的完整副本
        order_result_t result;           // 当前最新的订单状态（filled/cancel/done）
    };

    class order_ledger_t final
    {
        public:
            explicit order_ledger_t(const bool allow_close_today);

            void reload_config();

            void reload_position();

            void reset_margin(const long diff);

            void update_price_limits(const std::string& contract, const double max_price, const double min_price);

            ledger_view_t view(const std::string& contract) const;

            uint64_t owner_id(const std::shared_ptr<receptor_i>& receptor);

            strategy_position_state_t strategy_position(const uint64_t owner, const std::string& contract) const;

            int64_t strategy_inflight_volume(const uint64_t owner, const std::string& contract) const;

            /* 一次原子提交：在途量 + 完整订单记录 */
            void place(const uint64_t id, const decision_t& decision,
                const place_order_t& order, const order_result_t& initial_result,
                const uint64_t owner = 0);

            /* 校验累计量并返回给策略的订单状态。本次成交、撤单量以账本实际增量为准。 */
            std::optional<order_result_t> apply_report(uint64_t strategy_id, const order_result_t& incoming);

            /* 保留只关心是否成功应用的账本接口。 */
            bool apply(const uint64_t strategy_id, const order_result_t& incoming);

            void on_position(const query_position_t& position);

            void on_capital(const query_customercapital_t& capital);

            void bind_order_ids(const uint64_t td_id, const uint64_t strategy_id);

            bool try_bind_order_ids(uint64_t td_id, uint64_t strategy_id);

            uint64_t find_strategy_order_id(const uint64_t td_id) const;

            bool find_td_order_id(const uint64_t strategy_id, uint64_t& td_id) const;

            void remove_completed_order(const uint64_t td_id);

            void remove_completed_strategy_order(uint64_t strategy_id);

            order_result_t result_for(const uint64_t strategy_id) const;

            std::size_t tracked_order_count() const;

            bool has_tracked_order(const uint64_t strategy_id) const;

            // 兼容使用旧账本方法名的 C++ 调用方。
            void map_id(uint64_t td_id, uint64_t strategy_id);
            uint64_t translate(uint64_t td_id) const;
            bool rget(uint64_t strategy_id, uint64_t& td_id) const;
            void clean(uint64_t td_id);

        private:
            struct order_owner_t
            {
                uint64_t id = 0;
                std::weak_ptr<receptor_i> receptor;
            };

            using position_t = position_snapshot_t;

            struct risk_limits_t
            {
                // 本系统允许使用的总保证金预算，不是柜台 Available，也不是当前闲置资金。
                double margin_budget = 0;
                int default_max_size = 0;
                int default_max_net_size = 0;
                std::map<std::string, int>    max_position_by_contract;
                std::map<std::string, int>    max_net_position_by_contract;
                std::map<std::string, double> margin_rate_by_contract;
                std::map<std::string, int>    close_order_policy_by_contract;
                std::map<std::string, double> max_price_by_contract;
                std::map<std::string, double> min_price_by_contract;
            };

            self_trade_view_t build_self_trade_view(const std::string& contract) const;

            double total_margin_cost() const;

            void erase_order_by_strategy_id(uint64_t strategy_id);

            double margin_rate(const std::string& contract) const;

            double calc_margin_cost(const std::string& contract, const position_t& position) const;

            static void reserve_order_volume(position_t& position, place_order_t::direction_t direction, int64_t volume);

        private:
            mutable std::mutex mutex_;
            risk_limits_t risk_limits_;
            uint64_t next_owner_id_   = 1;
            bool allow_close_today_   = true;
            bool capital_from_conf_   = false;
            bool positions_from_conf_ = false;
            std::map<uint64_t, uint64_t> strategy_order_ids_by_td_id_;
            std::map<uint64_t, uint64_t> td_order_ids_by_strategy_id_;
            std::map<std::string, position_t> positions_;
            std::map<const receptor_i*, order_owner_t> order_owners_;
            std::map<uint64_t, inflight_order_t> inflight_orders_;
            std::map<uint64_t, std::map<std::string, strategy_position_state_t>> strategy_positions_;
    };

    } // namespace trade
} // namespace ploutus

#endif
