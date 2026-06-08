/*
 * 2026 Hvate
 * All rights reserved.
 */

#include "clock_time_t.h"
#include <cassert>

using namespace ploutus::time;
using ploutus::time::duration_t;

static const long MILLI2MICRO = 1000;

clock_time_t::clock_time_t(hour_t hour, minute_t minute, second_t second, micro_t micro)
    : base_t(hour, minute, second, micro)
{
    assert(hour < 24);
    assert(minute < 60);
    assert(second <= 60);
    assert(micro < 1000 * 1000);
}

static const size_t TIMESTRLEN = sizeof("00:00:00.000000") - 1;

clock_time_t::clock_time_t(const std::string & str)
    : base_t(ploutus::time::duration_from_string(str))
    {
    assert(str.length() <= TIMESTRLEN);
    assert(duration_t(*this) < duration_t(24, 0, 1));
}


clock_time_t::operator std::string() const
{
    std::string str = ploutus::time::to_simple_string(duration_t(*this));
    if (str.length() > TIMESTRLEN)
    {
        return str.substr(0, TIMESTRLEN);
    }
    else if (str.length() < TIMESTRLEN)
    {
        return str + ".000000";
    }
    return str;
}
