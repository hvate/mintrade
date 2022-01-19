/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 * @author Ping Xu
 */

#include "clock_range_t.h"
#include "utils.h"
#include <cassert>

using namespace ploutus::time;
using namespace std;
using ploutus::time::str2nano;
using ploutus::time::nano_in_day;
using ploutus::time::nano_to_string;

bool clock_range_t::is_within(uint64_t nanos)
{
    return (nano_in_day(nanos) >= nano_in_day(start_)
            && nano_in_day(nanos) <= nano_in_day(end_));
}

bool clock_range_t::is_after(uint64_t nanos)
{
    return (nano_in_day(nanos) > nano_in_day(end_));
}

bool clock_range_t::is_before(uint64_t nanos)
{
    return (nano_in_day(nanos) < nano_in_day(start_));
}

void clock_range_t::set_range(const string &start, const string &end)
{
    start_ = str2nano(start);
    end_ = str2nano(end);
}

clock_range_t::clock_range_t(const string &start, const string &end):
    start_(str2nano(start)),
    end_(str2nano(end))
{
    assert(nano_in_day(start_) <= nano_in_day(end_));
}

clock_range_t::clock_range_t(const string &start_end):
    start_(str2nano(start_end.substr(0, start_end.find("-")))),
    end_(str2nano(start_end.substr(start_end.find("-")+1)))
{
    assert(nano_in_day(start_) <= nano_in_day(end_));
}
