/*
 * 2026 Hvate
 * All rights reserved.
 *
 * md_merger_t — 多路行情主备合并：同一合约同时订阅多个行情源，先到先用，去重保序。
 *
 * 对上游（Ss / 策略）它就是一个普通行情源（sender_i），对下游每个真实行情源各订阅一次。
 * 任一路断流、卡顿或落后时，其余路的 tick 自然成为「最先到的那条」，切换无需判定、没有间隙。
 * 详见 docs/MD_FAILOVER.md。
 */
#ifndef __PLOUTUS_EXCHANGE_MD_MERGER_T__
#define __PLOUTUS_EXCHANGE_MD_MERGER_T__

#include "ploutus/interface/sender_i.h"
#include "ploutus/interface/lifecycle_i.h"

#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace ploutus
{
    namespace exchange
    {
        /*
         * 多路行情合并器。
         *
         * 判定同一 tick：日内时刻（毫秒）+ 累计成交量 + 最新价 + 一档买卖价量。
         * 不比较日期：各柜台夜盘 ActionDay / TradingDay 口径不一，日期不可靠。
         * 判定新旧：同一交易日内累计成交量不回退；成交量相同时日内时刻不回退。
         * 逐笔委托 / 逐笔成交（l2_order / l2_trade）按 seq_num 去重；无 seq_num 时固定用一路，该路断流再换。
         *
         * 线程：各行情源在自己的线程上回调；同一订阅的判定与下发在一把锁内完成，保证下发顺序。
         * 订阅 / 退订语义与 FTDC 行情一致：SUB_MKT 回 ACK_MKT，UNS_MKT 退掉该 receptor 的全部订阅并回 AKU_MKT。
         */
        class md_merger_t final : public i::sender_i, public i::lifecycle_i
        {
            public:
                struct options_t
                {
                    // 某一路在其他路仍有行情时停止推送超过此时长，记 E 日志告警。
                    std::chrono::milliseconds silence_alarm{ 5000 };
                    // 交易所时间与本机时间相差超过此值的 tick 视为坏数据丢弃（每个订阅的第一条除外，
                    // 以免丢掉订阅时柜台补发的上一时段快照）。0 关闭此检查。
                    std::chrono::milliseconds max_clock_skew{ std::chrono::minutes(30) };
                    // 各路送来的全是「旧」tick、且已这么久没有下发任何 tick 时，认为基准被坏数据污染，
                    // 重置基准恢复下发（记 E 日志）。
                    std::chrono::milliseconds stall_reset{ 10000 };
                    // 某一路落后最快一路超过此时长，记 W 日志（每路每分钟最多一条）。
                    std::chrono::milliseconds lag_alarm{ 1000 };
                };

                struct source_stats_t
                {
                    std::string name;
                    uint64_t first = 0;          // 由这一路最先送达并下发的 tick 数
                    uint64_t duplicate = 0;      // 其他路已送达、被去重丢弃的 tick 数
                    uint64_t stale = 0;          // 比已下发 tick 还旧、被丢弃的 tick 数
                    uint64_t rejected = 0;       // 时间与本机相差过大、被丢弃的 tick 数
                    double avg_lag_ms = 0;       // 去重时相对最快一路的平均落后（毫秒）
                    bool silent = false;         // 当前是否处于断流告警状态
                    int64_t last_tick_age_ms = -1;  // 距上一条 tick 的毫秒数；从未收到为 -1
                };

                using source_t = std::pair<std::string, std::shared_ptr<i::sender_i>>;

                /*
                 * @param sources 名字 + 行情源，至少一个；名字只用于日志和统计。
                 */
                explicit md_merger_t(std::vector<source_t> sources);
                md_merger_t(std::vector<source_t> sources, options_t options);
                ~md_merger_t();
                md_merger_t(const md_merger_t&) = delete;
                md_merger_t& operator=(const md_merger_t&) = delete;

                /* SUB_MKT / UNS_MKT。 */
                virtual void send(protobuf::msg_t& req, std::shared_ptr<i::receptor_i> receptor) override final;

                /* 各路统计，顺序与构造时一致。 */
                std::vector<source_stats_t> stats() const;

                /* 退掉全部订阅，再依次关停实现了 lifecycle_i 的行情源（源也单独登记给 engine 时重复关停无害）。 */
                void shutdown() override;

            private:
                struct source_state_t;
                class impl_t;
                std::shared_ptr<impl_t> impl_;
        };
    }
}

#endif
