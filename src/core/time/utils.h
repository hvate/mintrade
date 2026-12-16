/*
 * 2026 Hvate
 * All rights reserved.
 *
 * utils — 时间小工具：钟点（当天纳秒）换算、日盘 / 夜盘判断、"HH:MM[:SS]" 解析、时刻转字符串。
 */
#ifndef __PLOUTUS_TIME_UTILS__
#define __PLOUTUS_TIME_UTILS__

#include "calendar_time_t.h"

#include <cstdio>
#include <string>
#include <cstdint>

namespace ploutus
{
    namespace time
    {
        inline constexpr uint64_t sec_to_nano = 1000000000;
        inline constexpr uint64_t nano_at_6am = 6ULL * 60 * 60 * sec_to_nano;
        inline constexpr uint64_t nano_per_day = 24ULL * 60 * 60 * sec_to_nano;

        /*
         * 时刻（或钟点）→ 当天钟点的纳秒数，6 点之前的加 24 小时。
         * 跨零点的夜盘 "21:00-01:00" 因此成了 "21:00-25:00"，可以直接比大小。
         */
        static inline uint64_t nano_in_day(uint64_t nanos)
        {
            const uint64_t in_day = nanos % nano_per_day;
            return (in_day > nano_at_6am) ? in_day : in_day + nano_per_day;
        }

        /* 6 点到 16 点之间（日盘）。 */
        static inline bool nano_is_day(uint64_t nanos)
        {
            const uint64_t in_day = nano_in_day(nanos);
            return (in_day > nano_at_6am && in_day < 16ULL * 60 * 60 * sec_to_nano);
        }

        /* 21 点到次日 3 点之间（夜盘）。 */
        static inline bool nano_is_nite(uint64_t nanos)
        {
            const uint64_t in_day = nanos % nano_per_day;
            return (in_day >= 21ULL * 60 * 60 * sec_to_nano || in_day < 3ULL * 60 * 60 * sec_to_nano);
        }

        /*
         * "HH:MM" 或 "HH:MM:SS" → 钟点纳秒数（6 点之前的加 24 小时，即 1 点记作 25:00）；空串返回 0。
         * 格式不对时 std::stoull 抛异常（配置解析期调用）。
         */
        static inline uint64_t str2nano(const std::string& str)
        {
            if (str.empty()) return 0;

            const auto first_colon = str.find(":");
            const auto hours = std::stoull(str.substr(0, first_colon));
            const auto mins_secs = str.substr(first_colon + 1);

            uint64_t mins;
            uint64_t secs;
            const auto second_colon = mins_secs.find(":");
            if (second_colon == std::string::npos)
            {
                mins = std::stoull(mins_secs);
                secs = 0;
            }
            else
            {
                mins = std::stoull(mins_secs.substr(0, second_colon));
                secs = std::stoull(mins_secs.substr(second_colon + 1));
            }

            return nano_in_day(((hours * 60 + mins) * 60 + secs) * sec_to_nano);
        }

        /* 时刻（nano_since_epoch）→ "YYYYMMDDTHH:MM:SS.ffffff"。 */
        static inline std::string nano_to_string(uint64_t nanos)
        {
            return std::string(calendar_time_t::from_nano_since_epoch(nanos));
        }

        /* 钟点（str2nano / clock_range_t 的取值，不是时刻）→ "H:MM:SS"，有小数时加 ".ffffff"；6 点前的显示成 24 点以后。 */
        static inline std::string clock_nano_to_string(uint64_t nanos)
        {
            const uint64_t n = nano_in_day(nanos);
            const uint64_t total_secs = n / sec_to_nano;
            const uint64_t subsec = n % sec_to_nano;
            const uint64_t hours = total_secs / 3600;
            const uint64_t mins = (total_secs % 3600) / 60;
            const uint64_t secs = total_secs % 60;

            int len;
            char buf[32];

            if (subsec == 0)
            {
                len = snprintf(buf, sizeof(buf), "%llu:%02llu:%02llu",
                    static_cast<unsigned long long>(hours),
                    static_cast<unsigned long long>(mins),
                    static_cast<unsigned long long>(secs));
            }
            else
            {
                len = snprintf(buf, sizeof(buf), "%llu:%02llu:%02llu.%06llu",
                    static_cast<unsigned long long>(hours),
                    static_cast<unsigned long long>(mins),
                    static_cast<unsigned long long>(secs),
                    static_cast<unsigned long long>(subsec / 1000));
            }

            return std::string(buf, static_cast<size_t>(len));
        }
    }
}

#endif
