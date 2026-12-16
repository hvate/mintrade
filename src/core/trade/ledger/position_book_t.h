/*
 * 2026 Hvate
 * All rights reserved.
 *
 * position_book_t — 账户持仓（Position Manager）：按合约的今昨仓、在途开平、持仓保证金金额，各策略当日持仓，
 * 柜台持仓快照的汇总与盘中持仓对账。保证金占用（margin_cost）由 margin_book_t 按这里的数量算。
 * 不带锁：只由 order_ledger_t 持账本锁调用。
 */
#ifndef __PLOUTUS_OMS_POSITION_BOOK_T__
#define __PLOUTUS_OMS_POSITION_BOOK_T__

#include "order_types_t.h"
#include "ploutus/trade/risk/risk_config_t.h"
#include "protobuf/query_t.pb.h"

#include <map>
#include <cmath>
#include <string>
#include <vector>
#include <cstdint>

namespace ploutus
{
    namespace trade
    {
        struct strategy_position_state_t
        {
            int64_t volume = 0;
            double  avg_filled_price = NAN;
        };

        class position_book_t final
        {
            public:
                using position_t = position_snapshot_t;

                /* 柜台持仓查询按合约汇总：数量（多头 ≥ 0、空头 ≤ 0）、UseMargin 金额和 CTP 保证金率（同一合约多行取大）。 */
                struct reported_t
                {
                    position_t position;            // 只填数量与 long/short_margin(_known)
                    double rate_by_money = 0.0;     // CTP 按金额保证金率；没给时为 0
                    double rate_by_volume = 0.0;    // CTP 按手数保证金率；没给时为 0
                };
                using reported_map_t = std::map<std::string, reported_t>;

                /* 一次盘中持仓对账的结果。 */
                struct check_t
                {
                    struct mismatch_t
                    {
                        std::string contract;       // 合约
                        int64_t ledger_long = 0;    // 账本多头（今 + 昨）
                        int64_t ledger_short = 0;   // 账本空头（今 + 昨，≤ 0）
                        int64_t counter_long = 0;   // 柜台多头
                        int64_t counter_short = 0;  // 柜台空头（≤ 0）
                        int checks = 0;             // 连续对不上的次数
                    };

                    bool checked = false;               // 查询成功，做了对账
                    std::size_t contracts = 0;          // 比对的合约数（账本或柜台有持仓的）
                    std::vector<mismatch_t> mismatches; // 连续 k_mismatch_checks 次及以上对不上的合约
                };

                /* 连续对不上几次才算不一致：避开成交回报和查询时点错开造成的一次性差额。 */
                static constexpr int k_mismatch_checks = 2;

                /* 把柜台持仓查询的行按合约汇总（同一合约多空、今昨分行）。 */
                static reported_map_t aggregate(const protobuf::query_position_t& position);

                /* 合约持仓，没有就建一条空的。 */
                position_t& at(const std::string& contract) { return positions_[contract]; }
                /* 合约持仓，没有时为空。 */
                const position_t* find(const std::string& contract) const;
                const std::map<std::string, position_t>& positions() const { return positions_; }
                std::map<std::string, position_t>& positions() { return positions_; }

                /*
                 * 按配置里的启动持仓（long_yesterday 等）重灌数量；数量变了的那一侧保证金金额记为未知。
                 * 配了持仓时之后的柜台持仓快照不覆盖数量（from_conf()）。空仓一侧保证金清零、记为已知。
                 */
                void restore_from_conf(const risk_config_t& config);
                bool from_conf() const { return from_conf_; }

                /*
                 * 启动持仓快照：没配持仓时数量换成柜台的；保证金金额换成柜台的 UseMargin，数量和柜台对不上的一侧记为未知。
                 * 快照里出现的合约都建一条持仓记录。
                 */
                void apply_snapshot(const reported_map_t& reported);

                /*
                 * 一笔回报的成交 / 撤单增量落到持仓。buy：委托是买（开多或买入平空）；filled / completed 为本次成交、
                 * 成交 + 撤单增量（带符号）。开仓成交加 fill_margin 到对应一侧保证金金额（valued 为假时该侧记为未知），
                 * 在途开仓预占和委托估值按 order_price 释放；平仓成交按剩余手数比例释放持仓保证金。
                 */
                position_t& apply_fill(const std::string& contract, place_order_t::direction_t direction, bool buy, int64_t filled,
                    int64_t completed, double fill_margin, bool valued, double order_price);

                /* 盘中持仓查询的应答与账本比数量（多头、空头各自的今 + 昨）；对不上的合约计数，连续 k_mismatch_checks 次才报。 */
                check_t check(const reported_map_t& reported);

                strategy_position_state_t strategy_position(uint64_t owner, const std::string& contract) const;
                void set_strategy_position(uint64_t owner, const std::string& contract, const strategy_position_state_t& state);
                /* 策略持仓按成交增量更新：同向加仓加权平均，反向减仓均价不变，穿过 0 时按成交价重新开始。 */
                void apply_strategy_fill(uint64_t owner, const std::string& contract, int64_t delta, double price);

                /* 日志标签（账本的标签，带账户名）；在打任何日志之前设置。 */
                void set_log_tag(const std::string& tag) { tag_ = tag; }

            private:
                std::string tag_ = "[order_ledger]";
                std::map<std::string, position_t> positions_;                                           // 合约 → 持仓
                std::map<uint64_t, std::map<std::string, strategy_position_state_t>> strategy_positions_; // 策略编号 → 合约 → 当日持仓
                std::map<std::string, int> mismatch_streak_;                                            // 合约 → 盘中对账连续对不上次数
                bool from_conf_ = false;                                                                // 数量来自 risk.conf
        };
    } // namespace trade
} // namespace ploutus

#endif
