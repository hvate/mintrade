/*
 * 2026 Hvate
 * All rights reserved.
 *
 * clock_range_t 实现 — 端点和时刻都换成钟点（nano_in_day）后比较。
 */

#include "utils.h"
#include "clock_range_t.h"
#include "ploutus/log/logger_t.h"

using namespace ploutus::time;
using ploutus::time::str2nano;
using ploutus::time::nano_in_day;
using ploutus::time::clock_nano_to_string;

static const char* const k_log_tag = "[clock_range]";

// 起点不晚于终点时写入 start / end 并返回 true；否则记警告、不改
static bool try_set_range(uint64_t& start, uint64_t& end,
                          const std::string& start_str, const std::string& end_str)
{
    const uint64_t start_n = str2nano(start_str);
    const uint64_t end_n   = str2nano(end_str);
    if (nano_in_day(start_n) > nano_in_day(end_n))
    {
        PLOUTUS_LOGW("{} start {} is after end {}", k_log_tag, start_str, end_str);
        return false;
    }
    start = start_n;
    end   = end_n;
    return true;
}

bool clock_range_t::is_within(uint64_t nanos) const
{
    const uint64_t now = nano_in_day(nanos);
    return (now >= nano_in_day(start_) && now <= nano_in_day(end_));
}

bool clock_range_t::is_after(uint64_t nanos) const
{
    return (nano_in_day(nanos) > nano_in_day(end_));
}

bool clock_range_t::is_before(uint64_t nanos) const
{
    return (nano_in_day(nanos) < nano_in_day(start_));
}

void clock_range_t::set_range(const std::string& start, const std::string& end)
{
    try_set_range(start_, end_, start, end);
}

void clock_range_t::set_range(uint64_t start, uint64_t end)
{
    if (nano_in_day(start) > nano_in_day(end))
    {
        PLOUTUS_LOGW("{} start {} is after end {}", k_log_tag, clock_nano_to_string(start), clock_nano_to_string(end));
        return;
    }
    start_ = start;
    end_   = end;
}

clock_range_t::clock_range_t(const std::string& start, const std::string& end)
  : start_(0), end_(0)
{
    try_set_range(start_, end_, start, end);
}

clock_range_t::clock_range_t(const std::string& start_end)
  : start_(0), end_(0)
{
    const auto dash = start_end.find("-");
    try_set_range(start_, end_, start_end.substr(0, dash), start_end.substr(dash + 1));
}
