/*
 * 2026 Hvate
 * All rights reserved.
 *
 * clock_range_t — 一天里的钟点区间（如一个交易时段），可跨零点（夜盘 "21:00-01:00"）。
 */
#ifndef __PLOUTUS_TIME_CLOCK_RANGE_T__
#define __PLOUTUS_TIME_CLOCK_RANGE_T__

#include <string>
#include <cstdint>

namespace ploutus
{
    namespace time
    {
        /*
         * 钟点区间 [start, end]，两端含。端点和传入的时刻都按 utils.h 的 nano_in_day 换算（6 点前加 24 小时）后比较，
         * 所以只看钟点、不看日期。起点晚于终点的区间不接受：构造时得到 [0, 0]，set_range 时保留原值，都会记警告。
         */
        class clock_range_t
        {
            public:
                /*
                 * @param start "HH:MM:SS" 或 "HH:MM"
                 * @param end   "HH:MM:SS" 或 "HH:MM"
                 */
                clock_range_t(const std::string& start, const std::string& end);

                /*
                 * @param start_end "HH:MM:SS-HH:MM:SS" 或 "HH:MM-HH:MM"
                 */
                clock_range_t(const std::string& start_end = "00:00:00-00:00:00");

                /* 时刻的钟点晚于终点。 */
                bool is_after(uint64_t nano_since_epoch) const;

                /* 时刻的钟点在区间内（含两端）。 */
                bool is_within(uint64_t nano_since_epoch) const;

                /* 时刻的钟点早于起点。 */
                bool is_before(uint64_t nano_since_epoch) const;

                /* 起点（str2nano 的取值）。 */
                uint64_t get_start() const
                {
                    return start_;
                }

                /* 终点（str2nano 的取值）。 */
                uint64_t get_end() const
                {
                    return end_;
                }

                /* 改区间；起点晚于终点时不改。 */
                void set_range(const std::string& start, const std::string& end);

                /* 同上，传钟点纳秒数。 */
                void set_range(uint64_t start, uint64_t end);

            private:
                uint64_t start_;  // 起点钟点（纳秒）
                uint64_t end_;    // 终点钟点（纳秒）
        };
    }
}

#endif
