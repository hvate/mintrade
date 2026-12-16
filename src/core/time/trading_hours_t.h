/*
 * 2026 Hvate
 * All rights reserved.
 *
 * trading_hours_t — 策略的交易时段：日盘 / 夜盘各段、整体起止（envelope）、收盘前只平不开的强平窗口。
 */
#ifndef __PLOUTUS_TIME_TRADING_HOURS_T__
#define __PLOUTUS_TIME_TRADING_HOURS_T__

#include "clock_range_t.h"

#include <string>
#include <vector>
#include <utility>

namespace ploutus
{
    namespace time
    {
        /*
         * 交易时段判定，只看钟点（见 clock_range_t）。
         * 时段 "HH:MM-HH:MM" 起止都在 9～15 点之间的归日盘，其余（含跨零点的）归夜盘。
         * 整体起止取配置的 stime / etime，不够覆盖各时段时自动放宽并记日志。
         */
        class trading_hours_t
        {
            public:
                trading_hours_t();

                /*
                 * 设时段，不设强平窗口。
                 * @param trading_hours 各时段 "HH:MM[:SS]-HH:MM[:SS]"
                 * @param stime         整体起点 "HH:MM[:SS]"
                 * @param etime         整体终点 "HH:MM[:SS]"
                 */
                void set_trading_hours(const std::vector<std::string>& trading_hours, const std::string& stime, const std::string& etime);

                /*
                 * 设时段，每段收盘前 force_flat_seconds 秒起到收盘为强平窗口。
                 * @param force_flat_seconds 强平窗口长度（秒）
                 */
                void set_trading_hours(const std::vector<std::string>& trading_hours, const std::string& stime, const std::string& etime, uint64_t force_flat_seconds);

                /*
                 * 设时段，按给定的强平时刻建强平窗口：[强平时刻 − force_flat_seconds, 强平时刻所在时段的收盘]。
                 * @param force_flat_time    强平时刻 "HH:MM[:SS]"
                 * @param force_flat_seconds 强平时刻之前提前多少秒
                 */
                void set_trading_hours(const std::vector<std::string>& trading_hours, const std::string& stime, const std::string& etime,
                    const std::vector<std::string>& force_flat_time, uint64_t force_flat_seconds);

                /* 时刻在整体起止内，且落在某个时段里。 */
                bool is_trading_hour(uint64_t nano_time) const;

                /* 时刻落在某个强平窗口里。 */
                bool is_force_close(uint64_t nano_time) const;

                /* 时刻落在某个日盘时段里。 */
                bool is_day_session(uint64_t nano_time) const;

                /* 整体起点（钟点纳秒）。 */
                uint64_t get_stime() const;

                /* 整体终点（钟点纳秒）。 */
                uint64_t get_etime() const;

                /* 把时段、整体起止、强平窗口打到 INFO 日志。 */
                void log() const;

            private:
                /* 三个 set_trading_hours 的公共部分：分日夜盘、建强平窗口、算整体起止、记日志。 */
                void reset(const std::vector<std::string>& trading_hours, const std::string& stime, const std::string& etime,
                    std::vector<uint64_t> force_flat_time, uint64_t force_flat_seconds);

                /* 按 force_flat_time_ / force_flat_nanos_ 和各时段算出强平窗口。 */
                void build_force_close_windows();

            private:
                uint64_t force_flat_nanos_ = 0;                                  // 强平时刻之前提前多少纳秒进入强平窗口
                std::vector<uint64_t> force_flat_time_;                          // 强平时刻（钟点纳秒）
                ploutus::time::clock_range_t trading_hours_;                     // 整体起止（envelope）
                std::vector<ploutus::time::clock_range_t> day_session_;          // 日盘各时段
                std::vector<ploutus::time::clock_range_t> night_session_;        // 夜盘各时段（含跨零点的）
                std::vector<std::pair<uint64_t, uint64_t>> force_close_windows_; // 强平窗口 [起, 止]（nano_in_day 后的钟点）
        };
    }
}

#endif
