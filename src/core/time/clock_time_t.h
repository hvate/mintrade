/*
 * 2026 Hvate
 * All rights reserved.
 *
 * clock_time_t — 本模块核心类型声明。
 */
#ifndef __PLOUTUS_TIME_CLOCK_TIME_T__
#define __PLOUTUS_TIME_CLOCK_TIME_T__

#include "time_t.h"
#include <string>

namespace ploutus
{
    namespace time
    {
        /*
        * time within one day which can be represented by a clock.
        */
        class clock_time_t : public time_t<duration_t, clock_time_t>
        {
            private:
                typedef time_t<duration_t, clock_time_t> base_t;

            public:
                typedef long micro_t;
                typedef duration_t::hour_type hour_t;
                typedef duration_t::min_type minute_t;
                typedef duration_t::sec_type second_t;

            public:
                clock_time_t(hour_t hour = 0, minute_t minute = 0, second_t second = 0, long micro = 0);
                explicit clock_time_t(const std::string& str);
                explicit clock_time_t(const duration_t& t)
                  : base_t(t)
                {
                }

                clock_time_t(const clock_time_t&) = default;
                clock_time_t& operator = (const clock_time_t&) = default;
                operator std::string() const;
        };
    }
}

#endif
