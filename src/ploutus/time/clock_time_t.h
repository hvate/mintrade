/* 2014 Zhenyu Wu
 * All rights reserved.
 */
#ifndef __PLOUTUS_TIME_CLOCK_TIME_T__
#define __PLOUTUS_TIME_CLOCK_TIME_T__

#include "time_t.h"
#include <boost/date_time/posix_time/posix_time.hpp>
#include <string>

namespace ploutus
{
    namespace time
    {
        /*
         * time within one day which can be represented by a clock.
         */
        class clock_time_t : public time_t<boost::posix_time::time_duration, clock_time_t>
        {
        private:
            typedef time_t<boost::posix_time::time_duration, clock_time_t> base_t;

        public:
            typedef boost::posix_time::time_duration::hour_type hour_t;
            typedef boost::posix_time::time_duration::min_type minute_t;
            typedef boost::posix_time::time_duration::sec_type second_t;
            typedef long micro_t;

        public:
            clock_time_t(hour_t hour = 0, minute_t minute = 0, second_t second = 0, long micro = 0);
            explicit clock_time_t(const std::string & str);
            explicit clock_time_t(const boost::posix_time::time_duration & t)
                : base_t(t)
            {
            }

            clock_time_t(const clock_time_t &) = default;
            clock_time_t & operator = (const clock_time_t&) = default;

            operator std::string() const;
        };
    }
}

#endif
