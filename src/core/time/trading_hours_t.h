/*
 * 2026 Hvate
 * All rights reserved.
 *
 * trading_hours_t — 本模块核心类型声明。
 */
#ifndef __PLOUTUS_TIME_TRADING_HOURS_T__
#define __PLOUTUS_TIME_TRADING_HOURS_T__

#include "clock_range_t.h"

#include <string>
#include <vector>

namespace ploutus
{
    namespace time
    {
        class trading_hours_t
        {
            public:
                trading_hours_t();
                /**
                 * @param hours           "HH:MM:SS-HH:MM:SS"
                 * @param force_flat_time "HH:MM:SS"
                */
                void set_trading_hours(std::vector<std::string> trading_hours, const std::string& stime, const std::string& etime);
                void set_trading_hours(std::vector<std::string> trading_hours, const std::string& stime, const std::string& etime, uint64_t force_flat_seconds);
                void set_trading_hours(std::vector<std::string> trading_hours, const std::string& stime, const std::string& etime, std::vector<std::string> force_flat_time, uint64_t force_flat_seconds);
                bool is_trading_hour(uint64_t nano_time);
                bool is_force_close(uint64_t nano_time);
                bool is_day_session(uint64_t nano_time);
                uint64_t get_stime();
                uint64_t get_etime();
                void log();

            private:
                uint64_t current_time_;
                uint64_t force_flat_nanos_;
                std::vector<uint64_t> force_flat_time_;
                ploutus::time::clock_range_t trading_hours_;
                std::vector<ploutus::time::clock_range_t> day_session_;
                std::vector<ploutus::time::clock_range_t> night_session_;

        };
    }
}
#endif
