/* 2014 Zhenyu Wu
 * All rights reserved.
 */
#ifndef __PLOUTUS_TIME_DURATION_t__
#define __PLOUTUS_TIME_DURATION_t__

#include <boost/date_time/posix_time/posix_time.hpp>
#include <boost/date_time/gregorian/gregorian.hpp>
namespace ploutus
{
    namespace time
    {
        typedef boost::posix_time::time_duration duration_t;
        typedef boost::gregorian::years years_t;
        typedef boost::gregorian::months months_t;
        typedef boost::gregorian::weeks weeks_t;
        typedef boost::gregorian::days days_t;
        typedef boost::posix_time::hours hours_t;
        typedef boost::posix_time::minutes minutes_t;
        typedef boost::posix_time::seconds seconds_t;
        typedef boost::posix_time::microseconds micros_t;
    }
}

#endif
