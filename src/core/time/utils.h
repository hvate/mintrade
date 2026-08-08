/*
 * 2026 Hvate
 * All rights reserved.
 *
 * utils — 本头文件类型与接口声明。
 */
#ifndef __PLOUTUS_TIME_UTILS__
#define __PLOUTUS_TIME_UTILS__

#include "calendar_time_t.h"

#include <cstdio>

namespace ploutus
{
    namespace time
    {
        static const uint64_t sec_to_nano = 1000000000;
        static const uint64_t nano_at_6am  =  6ULL * 60 * 60 * sec_to_nano;
        static const uint64_t nano_per_day = 24ULL * 60 * 60 * sec_to_nano;
        
        // for overnight session such as "21:00-01:00"
        // we consider it as "21:00-25:00"
        // add 24 hours for all timestamps before 6AM
        static inline uint64_t nano_in_day(uint64_t nanos)
        {
            uint64_t nanos_ = nanos % nano_per_day;
            return (nanos_ > nano_at_6am) ? nanos_ : nanos_ + nano_per_day;
        }

        static inline bool nano_is_day(uint64_t nanos)
        {
            uint64_t nanos_ = nano_in_day(nanos);
            return (nanos_ > nano_at_6am && nanos_ < 16ULL * 60 * 60 * sec_to_nano);
        }

        static inline bool nano_is_nite(uint64_t nanos)
        {
            uint64_t nanos_ = nanos % nano_per_day;
            return (nanos_ >= 21ULL * 60 * 60 * sec_to_nano || nanos_ < 3ULL * 60 * 60 * sec_to_nano);
        }
        
        // str format could be "HH:MM" or "HH:MM:SS"
        // timestamps before 6AM will be adjusted by 24 hours
        // ie., 1AM will be considered as 25:00
        static inline uint64_t str2nano(const std::string& str)
        {
            if (str.empty())
            {
                return 0;
            }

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

        static inline std::string nano_to_string(uint64_t nanos)
        {
            return std::string(calendar_time_t::from_nano_since_epoch(nanos));
        }

        // format intraday clock offset (from str2nano / clock_range_t), not epoch time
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
