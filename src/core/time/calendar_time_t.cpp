/*
 * 2026 Hvate
 * All rights reserved.
 */

#include "calendar_time_t.h"
#include <iomanip>

using namespace std;
using namespace std::chrono;
using namespace ploutus::time;

namespace 
{
    std::tuple<uint32_t, uint32_t, uint32_t> civil_from_days(uint32_t z) noexcept
    {
        static_assert(std::numeric_limits<uint32_t>::digits >= 20, "This algorithm has not been ported to a 16 bit signed integer");
        static_assert(std::numeric_limits<uint32_t>::digits >= 18, "This algorithm has not been ported to a 16 bit uint32_t integer");
        z += 719468;
        const uint32_t era = (z >= 0 ? z : z - 146096) / 146097;
        const uint32_t doe = static_cast<uint32_t>(z - era * 146097);          // [0, 146096]
        const uint32_t yoe = (doe - doe/1460 + doe/36524 - doe/146096) / 365;  // [0, 399]
        const uint32_t y   = static_cast<uint32_t>(yoe) + era * 400;
        const uint32_t doy = doe - (365*yoe + yoe/4 - yoe/100);                // [0, 365]
        const uint32_t mp  = (5*doy + 2)/153;                                  // [0, 11]
        const uint32_t d   = doy - (153*mp+2)/5 + 1;                           // [1, 31]
        const uint32_t m   = mp + (mp < 10 ? 3 : -9);                          // [1, 12]
        return std::tuple<uint32_t, uint32_t, uint32_t>(y + (m <= 2), m, d);
    }
    typedef duration<int, ratio_multiply<hours::period, ratio<24>>> days;
} // namespace

static const uint64_t kNanoPerSec = 1000000000;

static inline time_point<high_resolution_clock> _str2time(const std::string& str)
{
    std::tm tm = {};
    double frac = {};
    std::istringstream iss(str);
    iss >> std::get_time(&tm, "%Y%m%dT%H:%M:%S") >> frac;
    return high_resolution_clock::from_time_t(std::mktime(&tm)) + nanoseconds(static_cast<uint64_t>(frac* kNanoPerSec));
}

static inline time_point<high_resolution_clock> _str2time(const std::string& date, const std::string& time)
{
    // Must match _str2time(str) format "%Y%m%dT%H:%M:%S" (T, not space).
    // CTP Md uses calendar_time_t(ActionDay, UpdateTime.ms); a space made exchange
    // time always midnight → datum_t windows never reached is_ready (PUB_SIG=0).
    return _str2time(date + "T" + time);
}

calendar_time_t::calendar_time_t(const std::string& date, const std::string& time) 
  : tp_{_str2time(date, time)}
{
}

calendar_time_t::calendar_time_t(const std::string& str) 
  : tp_{_str2time(str)}
{
}

calendar_time_t::calendar_time_t(const tp_t& tp) 
  : tp_{tp}
{
}

static inline void _days2tm(const days& d, std::tm& tm)
{
    uint32_t year, month, day;
    std::tie(year, month, day) = civil_from_days(d.count());
    tm.tm_year = year - 1900;
    tm.tm_mon = month - 1;
    tm.tm_mday = day;
}

static inline void _time2tm(time_point<high_resolution_clock>::duration t, std::tm& tm)
{
    tm.tm_hour = duration_cast<hours>(t).count();
    t -= hours(tm.tm_hour);
    tm.tm_min = duration_cast<minutes>(t).count();
    t -= minutes(tm.tm_min);
    tm.tm_sec = duration_cast<seconds>(t).count();
}

calendar_time_t::operator std::string() const
{
    auto t = duration_since_epoch();
    auto d = duration_cast<days>(t);
    t -= d;
    std::tm tm = {};
    _days2tm(d, tm);
    _time2tm(t, tm);
    std::ostringstream oss;
    oss << std::put_time(&tm, "%Y%m%dT%H:%M:%S")
        << "."
        << setw(6) << setfill('0')
        << (nano_since_epoch() % kNanoPerSec) / 1000;
    return oss.str();
}

std::string calendar_time_t::date_str() const
{
    auto d = duration_cast<days>(duration_since_epoch());
    std::tm tm = {};
    _days2tm(d, tm);
    std::ostringstream oss;
    oss << std::put_time(&tm, "%Y%m%d");
    return oss.str();
}

std::string calendar_time_t::time_str() const
{
    auto t = duration_since_epoch();
    t -= duration_cast<days>(t);
    std::tm tm = {};
    _time2tm(t, tm);
    std::ostringstream oss;
    oss << std::put_time(&tm, "%H:%M:%S")
        << "."
        << setw(6) << setfill('0')
        << (nano_since_epoch() % kNanoPerSec) / 1000;
    return oss.str();
}

calendar_time_t calendar_time_t::local_time()
{
    return calendar_time_t(high_resolution_clock::now());
}

uint64_t calendar_time_t::sec2nano(uint64_t sec)
{
    return sec * kNanoPerSec;
}

static calendar_time_t _epoch("19700101T00:00:00");

uint64_t calendar_time_t::nano_since_epoch() const
{
    return (tp_ - _epoch.tp_).count();
}

uint32_t calendar_time_t::nano_in_day() const
{
    return nano_since_epoch() % (24ULL * 60 * 60 * 1000000000);
}

nanoseconds calendar_time_t::duration_since_epoch() const
{
    return (tp_ - _epoch.tp_);
}

calendar_time_t calendar_time_t::from_nano_since_epoch(uint64_t nano)
{
    return calendar_time_t(_epoch.tp_ + nanoseconds(nano));
}
