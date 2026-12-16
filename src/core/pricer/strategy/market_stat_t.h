/*
 * 2026 Hvate
 * All rights reserved.
 *
 * market_stat_t — 策略侧行情/因子/大单快照结构体。
 *
 * 由 regression_t 与各 *\_md_logic 维护，供 take/top/swing 等分支读取；
 * 时间戳均为纳秒（exchange 或 local，见各字段注释）。
 */
#ifndef __PLOUTUS_PRICER_STRATEGY_MARKET_STAT_T__
#define __PLOUTUS_PRICER_STRATEGY_MARKET_STAT_T__

#include <stdint.h>

namespace ploutus
{
    namespace pricer
    {
        namespace strategy
        {
            /* 最新一档行情快照（PUB_MKT 更新）。 */
            struct market_stat_t
            {
                uint64_t lastupdate;  // 交易所时间戳
                double   lastprice;
                double   bidprice1;
                double   askprice1;
                double   mid_px;      // 买卖中间价或单边价
                int      bidvolume1;
                int      askvolume1;
            };

            /* 固定周期 K 线（bar_interval / volume_bar 等逻辑使用）。 */
            struct bar_t
            {
                uint64_t stime;    // bar 起始（日内纳秒）
                uint64_t etime;    // bar 结束
                double   open_px;
                double   high_px;
                double   low_px;
                double   last_px;
                uint64_t svolume;  // bar 起始累计成交量
                uint64_t evolume;  // bar 结束累计成交量
            };

            /* 因子快照：与行情对齐后的 signal 值及中间价。 */
            struct signal_stat_t
            {
                uint64_t lastupdate;    // 对齐键：交易所时间或 local_time（见 signal_logic）
                uint64_t md_time;       // 对应行情 exchange 时间
                uint64_t local_time;    // 本地接收时间
                double   signal_value;  // 加权/合成因子
                double   raw_value;     // 原始因子
                double   mid_px;        // 因子时刻中间价
            };

            /* 大单（bigsig）事件：与 signal 同 tick 或滞后更新。 */
            struct bigsig_stat_t
            {
                uint64_t md_time;
                uint64_t bigsig_time;
                double   bigsig_value;
                double   bigsig_px;
                bool     valid;
            };
        }
    }
}

#endif
