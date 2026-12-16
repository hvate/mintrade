/*
 * 2026 Hvate
 * All rights reserved.
 *
 * order_ledger_t.h — Ts 唯一账本：在途订单与原子清算，对外一把锁。
 * 内部分三块：
 *   - 订单（本类）：在途订单、Td 单号映射、下单方编号、外部挂单簿（自成交检查）、限额与涨跌停；
 *   - 持仓 position_book_t（Position Manager）：今昨仓、在途开平、策略持仓、盘中持仓对账；
 *   - 保证金 margin_book_t（Margin Manager）：预算、保证金率、占用计算、资金快照与盘中资金对账。
 * 两块子账本不带锁，都在本类的锁里调用；一笔回报的校验、落仓、算保证金在同一次加锁里完成。
 */
#ifndef __PLOUTUS_OMS_ORDER_LEDGER_T__
#define __PLOUTUS_OMS_ORDER_LEDGER_T__

#include "order_types_t.h"
#include "ploutus/trade/risk/risk_config_t.h"
#include "margin_book_t.h"
#include "position_book_t.h"

#include "protobuf/msg_t.h"
#include "protobuf/order_t.pb.h"
#include "protobuf/query_t.pb.h"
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
    using ploutus::i::receptor_i;
    using ploutus::protobuf::msg_t;
    using ploutus::utils::symbol_parser_t;
    using ploutus::protobuf::place_order_t;
    using ploutus::protobuf::order_result_t;
    using ploutus::protobuf::query_position_t;
    using ploutus::protobuf::query_customercapital_t;

    // ---------------- 唯一账本 ----------------

    struct inflight_order_t
    {
        uint64_t ts_id = 0;    // 本地单号
        uint64_t td_id = 0;          // 柜台单号
        uint64_t owner_id = 0;       // 下单receptor的稳定编号
        std::string contract;        // 合约代码
        place_order_t::direction_t direction = place_order_t::OPEN; // 下单方向（规则链决策后的）
        int64_t original_volume = 0;     // 准入时的原始手数，带符号（买正卖负）
        double  last_known_avg_px = 0.0; // 上次已知成交均价
        place_order_t place_order;       // 下单请求的完整副本
        order_result_t result;           // 当前最新的订单状态（filled/cancel/done）
    };

    /* 账本当前状态（Account State 视图的账本部分），一次加锁取的副本。 */
    struct ledger_state_t
    {
        struct contract_t
        {
            std::string contract;               // 合约
            position_snapshot_t position;       // 数量、在途、保证金金额与占用
            double margin_rate = -1.0;          // risk.conf 保证金率；没配为 -1
        };

        std::vector<contract_t> contracts;      // 有持仓、在途或保证金占用的合约
        double margin_budget = 0.0;             // 保证金预算
        double total_margin = 0.0;              // 账本保证金占用合计
        bool budget_from_conf = false;          // 预算来自 risk.conf
        bool positions_from_conf = false;       // 持仓数量来自 risk.conf
        std::size_t inflight_orders = 0;        // 在途订单数
        std::size_t live_external_orders = 0;   // 仍在盘口的外部挂单数
    };

    class order_ledger_t final
    {
        public:
            /* log_name：账户名，日志标签带上它（"[order_ledger:<账户>]"）；空时为 "[order_ledger]"。 */
            order_ledger_t(bool allow_close_today, const risk_config_t& config, const std::string& log_name = {});

            /* 换成新的风控配置：限额、保证金率、配置里的涨跌停整表替换，删掉的条目回到默认值。不动持仓和行情给的涨跌停。 */
            void reload_config(const risk_config_t& config);

            /* 按配置里的启动持仓（long_yesterday 等）重灌持仓数量。 */
            void reload_position(const risk_config_t& config);

            void reset_margin(const long diff);

            /*
             * 行情给的当日涨跌停，优先于配置里的（symbol 的 max_price / min_price）；reload_config 不清掉它。
             * 无效值（见 types::valid_price_limits）清掉该合约行情给的涨跌停，回到配置值。
             */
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
            std::optional<order_result_t> apply_report(uint64_t ts_id, const order_result_t& incoming);

            void apply_position_snapshot(const query_position_t& position);

            void apply_capital_snapshot(const query_customercapital_t& capital);

            using capital_check_t = margin_book_t::capital_check_t;
            using position_check_t = position_book_t::check_t;

            /* 盘中定时资金查询的应答：与柜台对账（见 margin_book_t::check_capital），只打日志，不改预算。 */
            capital_check_t check_capital(const query_customercapital_t& capital);

            /* risk.conf capital_check_seconds：盘中查资金的间隔（秒），0 表示不查。 */
            int capital_check_seconds() const;

            /*
             * 盘中定时持仓查询的应答：多头、空头数量各自与柜台比（见 position_book_t::check），只打日志，不改账本。
             * 查询失败或没有行时返回 checked=false。
             */
            position_check_t check_positions(const query_position_t& position);

            /* risk.conf position_check_seconds：盘中查持仓的间隔（秒），0 表示不查。 */
            int position_check_seconds() const;

            /* 账本当前状态的副本（Account State 视图的账本部分）。 */
            ledger_state_t state() const;

            /* 绑定 Td 单号与 Ts 单号；任一方已绑定到别的单号时返回 false。 */
            bool bind_ids(uint64_t td_id, uint64_t ts_id);

            /* 在途单的 Td 单号；单不在途或还没绑定时返回 false。 */
            bool find_td_id(const uint64_t ts_id, uint64_t& td_id) const;

            /* 订单完结：删除在途记录与单号映射。 */
            void remove_order(uint64_t ts_id);

            order_result_t order_result(const uint64_t ts_id) const;

            bool has_order(const uint64_t ts_id) const;

            /*
             * 外部挂单簿：非本 Ts 下的委托，只用于自成交检查，不计入持仓和保证金。
             * remain_volume 带符号（买正卖负）；done 或剩余为 0 时视为已离开盘口。
             * from_snapshot=true 表示来自启动时的挂单查询：已有实时回报的委托以实时回报为准。
             */
            void apply_external_order(const std::string& contract, const std::string& exchange_id,
                double price, int64_t remain_volume, bool done, bool from_snapshot);

            /* 仍在盘口的外部挂单数 */
            std::size_t live_external_order_count() const;

            /* 把交易所委托标记为本 Ts 的委托（重启接管的旧单），不再计入外部挂单 */
            void mark_own_order(const std::string& contract, const std::string& exchange_id);

            /*
             * 接管上次运行留下、仍在柜台挂着的订单。
             * current 为柜台查到的累计状态；只为剩余未成交部分冻结仓位 / 保证金，
             * 已成交部分已体现在启动时的柜台持仓快照里，不重复记账。
             */
            void adopt_order(uint64_t id, const place_order_t& order, const order_result_t& current, uint64_t owner);

            /* 订单改由 owner 管理（策略认领时） */
            void set_order_owner(uint64_t id, uint64_t owner);

            /* 策略认领时写入其当日持仓（来自订单流水 + 柜台最终状态） */
            void set_strategy_position(uint64_t owner, const std::string& contract, const strategy_position_state_t& state);

        private:
            struct order_owner_t
            {
                uint64_t id = 0;
                std::weak_ptr<receptor_i> receptor;
            };

            using position_t = position_snapshot_t;

            /* 订单准入用的限额（保证金预算和保证金率在 margin_book_t）。 */
            struct risk_limits_t
            {
                int default_max_size = 0;
                int default_max_net_size = 0;
                int position_check_seconds = 0;
                std::map<std::string, int>    max_position_by_contract;
                std::map<std::string, int>    max_net_position_by_contract;
                std::map<std::string, int>    close_policy_by_contract;
                std::map<std::string, risk_config_t::price_limit_t> price_limit_by_contract;  // 配置里的涨跌停
            };

            /* 一个合约实际生效的限额：按品种配了用配置，没配用默认值；*_from_conf 表示该项来自按品种配置。 */
            struct effective_limits_t
            {
                int max_size = 0;
                int max_net_size = 0;
                int close_order = 0;
                bool max_size_from_conf = false;
                bool max_net_size_from_conf = false;
                bool close_order_from_conf = false;
            };

            static effective_limits_t effective_limits(const risk_limits_t& limits, const std::string& contract);

            /* 加载配置后打默认限额和每个相关合约生效的限额；previous 非空（重载）时再打相对上次的变化，按品种配置被删的打 WARN。 */
            void log_limits_no_lock(const risk_limits_t* previous) const;

            self_trade_view_t build_self_trade_view(const std::string& contract) const;

            double total_margin_cost() const { return margin_book_t::total(positions_.positions()); }

            void erase_order_no_lock(uint64_t ts_id);

            /* 按当前数量重算合约保证金占用。 */
            void refresh_margin_cost(const std::string& contract, position_t& position) const;

            /* 持仓快照应用后：打账本与 CTP 的对照（数量、UseMargin、保证金率），对不上或保证金未知时 WARN。 */
            void log_position_against_snapshot(const std::string& contract, const position_t& current,
                                               const position_book_t::reported_t& reported) const;

            /* 登记在途单（place / adopt_order 共用）：写订单记录，按 reserve_volume 预占仓位；返回该合约持仓。 */
            position_t& track_order_no_lock(uint64_t id, uint64_t owner, place_order_t::direction_t direction,
                const place_order_t& order, const order_result_t& result, int64_t reserve_volume);

            /* 交易所委托是本 Ts 自己的：不再当外部挂单参与自成交检查。 */
            void mark_own_order_no_lock(const std::string& contract, const std::string& exchange_id);

        private:
            std::string tag_;               // 日志标签，构造后不变
            mutable std::mutex mutex_;
            risk_limits_t risk_limits_;
            std::map<std::string, risk_config_t::price_limit_t> market_price_limits_;  // 行情给的当日涨跌停，优先于配置
            uint64_t next_owner_id_   = 1;
            bool allow_close_today_   = true;
            bool limits_loaded_       = false;
            position_book_t positions_;   // 持仓（Position Manager）
            margin_book_t margin_;        // 保证金（Margin Manager）
            // Td 单号 → Ts 单号，只用来挡同一个 Td 单号绑到两笔单上；反方向就是在途记录里的 td_id
            std::map<uint64_t, uint64_t> ts_ids_by_td_id_;
            std::map<const receptor_i*, order_owner_t> order_owners_;
            std::map<uint64_t, inflight_order_t> inflight_orders_;

            struct external_order_t
            {
                std::string contract;
                double  price = 0.0;
                int64_t remain_volume = 0;
                bool    live = false;   // 仍在盘口
                bool    own = false;    // 实为本 Ts 自己的委托（快照误收），此后忽略
            };
            // key：合约 + "|" + 交易所委托编号
            std::map<std::string, external_order_t> external_orders_;

            static std::string external_order_key(const std::string& contract, const std::string& exchange_id);
    };

    } // namespace trade
} // namespace ploutus

#endif
