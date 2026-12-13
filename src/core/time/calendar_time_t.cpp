/*
 * 2026 Hvate
 * All rights reserved.
 */

#include "calendar_time_t.h"
#include <ctime>
#include <iomanip>
#include <sstream>
#include <string_view>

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
        const uint32_t era = z / 146097;  // z 为无符号，仅支持 1970 年以后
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

namespace
{
    // 通用解析："%Y%m%dT%H:%M:%S" 交给 get_time，后面的小数按 double 读，mktime 按本地时区换算。
    // 格式不规整的走这里；规整的走 parse_fast，结果和这里逐位一致
    time_point<high_resolution_clock> parse_with_stream(const std::string& str)
    {
        std::tm tm = {};
        double frac = {};
        std::istringstream iss(str);
        iss >> std::get_time(&tm, "%Y%m%dT%H:%M:%S") >> frac;
        return high_resolution_clock::from_time_t(std::mktime(&tm)) + nanoseconds(static_cast<uint64_t>(frac * kNanoPerSec));
    }

    struct civil_time_t
    {
        int year;
        int month;
        int day;
        int hour;
        int minute;
        int second;
        uint64_t frac_ns;
    };

    // s[pos, pos + n) 全是数字时读出来
    bool read_digits(std::string_view s, size_t pos, size_t n, int& value)
    {
        value = 0;
        for (size_t i = pos; i < pos + n; ++i)
        {
            if (s[i] < '0' || s[i] > '9')
            {
                return false;
            }
            value = value * 10 + (s[i] - '0');
        }
        return true;
    }

    // "YYYYMMDD"，范围和 get_time 的 %Y%m%d 一样（日不按月份核对，交给 mktime 进位）
    bool parse_date(std::string_view s, civil_time_t& t)
    {
        return s.size() == 8
            && read_digits(s, 0, 4, t.year)
            && read_digits(s, 4, 2, t.month)
            && read_digits(s, 6, 2, t.day)
            && t.year >= 1970
            && t.month >= 1 && t.month <= 12
            && t.day >= 1 && t.day <= 31;
    }

    // "HH:MM:SS"，可带 "." 加 1～15 位小数。小数和 parse_with_stream 一样先成 double（d / 10^n 与 strtod
    // 都是对同一个十进制数取最近的 double）再乘 1e9 截断，所以纳秒数逐位一致
    bool parse_time(std::string_view s, civil_time_t& t)
    {
        if (s.size() < 8
            || s[2] != ':'
            || s[5] != ':'
            || !read_digits(s, 0, 2, t.hour)
            || !read_digits(s, 3, 2, t.minute)
            || !read_digits(s, 6, 2, t.second)
            || t.hour > 23
            || t.minute > 59
            || t.second > 59)
        {
            return false;
        }

        t.frac_ns = 0;
        if (s.size() == 8)
        {
            return true;
        }

        static const double kPow10[] = { 1e0, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e9, 1e10, 1e11, 1e12, 1e13, 1e14, 1e15 };
        const size_t digits = s.size() - 9;
        if (s[8] != '.' || digits < 1 || digits > 15)
        {
            return false;
        }

        uint64_t value = 0;
        for (size_t i = 9; i < s.size(); ++i)
        {
            if (s[i] < '0' || s[i] > '9')
            {
                return false;
            }
            value = value * 10 + static_cast<uint64_t>(s[i] - '0');
        }

        const double frac = static_cast<double>(value) / kPow10[digits];
        t.frac_ns = static_cast<uint64_t>(frac * kNanoPerSec);
        return true;
    }

    // 当天 0 点（本地时区）的 time_t。mktime 每次都要读时区，还要拿 glibc 的全局锁，
    // 行情几个分发线程同时解析时会排队：每个线程记住最近一天的结果，换日才再算
    bool local_midnight(const civil_time_t& t, time_t& midnight)
    {
        struct cache_t
        {
            int day_key = 0;
            time_t midnight = 0;
        };
        static thread_local cache_t cache;

        const int day_key = t.year * 10000 + t.month * 100 + t.day;
        if (cache.day_key != day_key)
        {
            std::tm tm = {};
            tm.tm_year = t.year - 1900;
            tm.tm_mon = t.month - 1;
            tm.tm_mday = t.day;
            const time_t result = std::mktime(&tm);
            if (result == static_cast<time_t>(-1))
            {
                return false;
            }
            cache.day_key = day_key;
            cache.midnight = result;
        }

        midnight = cache.midnight;
        return true;
    }

    // 规整格式：日期 "YYYYMMDD"、时间 "HH:MM:SS[.小数]"。不规整返回 false
    bool parse_fast(std::string_view date, std::string_view time, time_point<high_resolution_clock>& tp)
    {
        civil_time_t t;
        time_t midnight = 0;
        if (!parse_date(date, t) || !parse_time(time, t) || !local_midnight(t, midnight))
        {
            return false;
        }

        const time_t seconds = midnight + t.hour * 3600 + t.minute * 60 + t.second;
        tp = high_resolution_clock::from_time_t(seconds) + nanoseconds(t.frac_ns);
        return true;
    }
} // namespace

static inline time_point<high_resolution_clock> _str2time(const std::string& str)
{
    const std::string_view view(str);
    time_point<high_resolution_clock> tp;
    if (view.size() > 9 && view[8] == 'T' && parse_fast(view.substr(0, 8), view.substr(9), tp))
    {
        return tp;
    }
    return parse_with_stream(str);
}

static inline time_point<high_resolution_clock> _str2time(const std::string& date, const std::string& time)
{
    time_point<high_resolution_clock> tp;
    if (parse_fast(date, time, tp))
    {
        return tp;
    }

    // Must match _str2time(str) format "%Y%m%dT%H:%M:%S" (T, not space).
    // CTP Md uses calendar_time_t(ActionDay, UpdateTime.ms); a space made exchange
    // time always midnight → datum_t windows never reached is_ready (PUB_SIG=0).
    return parse_with_stream(date + "T" + time);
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
