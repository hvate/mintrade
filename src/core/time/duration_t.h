/*
 * 2026 Hvate
 * All rights reserved.
 *
 * time_duration — 本头文件类型与接口声明。
 */
#ifndef __PLOUTUS_TIME_DURATION_T__
#define __PLOUTUS_TIME_DURATION_T__

#include <string>
#include <sstream>
#include <stdint.h>

namespace ploutus
{
    namespace time
    {
        class time_duration
        {
            public:
                typedef long sec_type;
                typedef long min_type;
                typedef long hour_type;

                time_duration() : ticks_(0) {}

                time_duration(hour_type hours, min_type minutes, sec_type seconds, long fractional_seconds = 0)
                  : ticks_(to_ticks(hours, minutes, seconds, fractional_seconds))
                {
                }

                explicit time_duration(long long ticks) : ticks_(ticks) {}

                long long total_microseconds() const { return ticks_; }
                long long total_nanoseconds() const { return ticks_ * 1000; }
                long total_seconds() const { return static_cast<long>(ticks_ / kTicksPerSecond); }
                hour_type hours() const { return static_cast<hour_type>(ticks_ / kTicksPerHour); }
                long fractional_seconds() const { return static_cast<long>(ticks_ % kTicksPerSecond); }
                min_type minutes() const { return static_cast<min_type>((ticks_ / kTicksPerMinute) % 60); }
                sec_type seconds() const { return static_cast<sec_type>((ticks_ / kTicksPerSecond) % 60); }

                time_duration& operator+=(const time_duration& rhs)
                {
                    ticks_ += rhs.ticks_;
                    return *this;
                }

                time_duration& operator-=(const time_duration& rhs)
                {
                    ticks_ -= rhs.ticks_;
                    return *this;
                }

                friend time_duration operator+(time_duration lhs, const time_duration& rhs)
                {
                    lhs += rhs;
                    return lhs;
                }

                friend time_duration operator-(time_duration lhs, const time_duration& rhs)
                {
                    lhs -= rhs;
                    return lhs;
                }

                friend bool operator==(const time_duration& lhs, const time_duration& rhs)
                {
                    return lhs.ticks_ == rhs.ticks_;
                }

                friend bool operator!=(const time_duration& lhs, const time_duration& rhs)
                {
                    return !(lhs == rhs);
                }

                friend bool operator<(const time_duration& lhs, const time_duration& rhs)
                {
                    return lhs.ticks_ < rhs.ticks_;
                }

                friend bool operator>(const time_duration& lhs, const time_duration& rhs)
                {
                    return rhs < lhs;
                }

                friend bool operator<=(const time_duration& lhs, const time_duration& rhs)
                {
                    return !(rhs < lhs);
                }

                friend bool operator>=(const time_duration& lhs, const time_duration& rhs)
                {
                    return !(lhs < rhs);
                }

            private:
                static long long to_ticks(hour_type hours, min_type minutes, sec_type seconds, long fractional_seconds)
                {
                    return static_cast<long long>(hours) * kTicksPerHour
                        + static_cast<long long>(minutes) * kTicksPerMinute
                        + static_cast<long long>(seconds) * kTicksPerSecond
                        + static_cast<long long>(fractional_seconds);
                }

                long long ticks_;
                static const long long kTicksPerSecond = 1000000;
                static const long long kTicksPerMinute = 60 * kTicksPerSecond;
                static const long long kTicksPerHour = 60 * kTicksPerMinute;
        };

        struct years_t
        {
            long n;
            explicit years_t(long n_) : n(n_) {}
            operator time_duration() const { return time_duration(0, 0, n * 365 * 86400); }
        };

        struct months_t
        {
            long n;
            explicit months_t(long n_) : n(n_) {}
            operator time_duration() const { return time_duration(0, 0, n * 30 * 86400); }
        };

        struct weeks_t
        {
            long n;
            explicit weeks_t(long n_) : n(n_) {}
            operator time_duration() const { return time_duration(0, 0, n * 7 * 86400); }
        };

        struct days_t
        {
            long n;
            explicit days_t(long n_) : n(n_) {}
            operator time_duration() const { return time_duration(0, 0, n * 86400); }
        };

        struct hours_t
        {
            long n;
            explicit hours_t(long n_) : n(n_) {}
            operator time_duration() const { return time_duration(n, 0, 0); }
        };

        struct minutes_t
        {
            long n;
            explicit minutes_t(long n_) : n(n_) {}
            operator time_duration() const { return time_duration(0, n, 0); }
        };

        struct seconds_t
        {
            long n;
            explicit seconds_t(long n_) : n(n_) {}
            operator time_duration() const { return time_duration(0, 0, n); }
        };

        struct microseconds_t
        {
            long n;
            explicit microseconds_t(long n_) : n(n_) {}
            operator time_duration() const { return time_duration(0, 0, 0, n); }
        };

        inline time_duration duration_from_string(const std::string& str)
        {
            char dot = 0;
            long hour = 0;
            long frac = 0;
            long minute = 0;
            long second = 0;
            char colon1 = 0;
            char colon2 = 0;

            std::istringstream iss(str);
            iss >> hour >> colon1 >> minute >> colon2 >> second;

            if (iss >> dot >> frac) 
            {
                for (int scale = 100000; frac < 100000 && scale > 1; scale /= 10) 
                {
                    frac *= 10;
                }
            }

            return time_duration(hour, minute, second, frac);
        }

        inline std::string to_simple_string(const time_duration& d)
        {
            std::ostringstream oss;
            oss << d.hours() << ':';
            if (d.minutes() < 10) 
            {
                oss << '0';
            }
            oss << d.minutes() << ':';

            if (d.seconds() < 10) 
            {
                oss << '0';
            }

            oss << d.seconds();

            const auto frac = d.fractional_seconds();
            if (frac != 0) 
            {
                oss << '.' << frac;
            }

            return oss.str();
        }

        typedef microseconds_t micros_t;
        typedef time_duration duration_t;
    }
}
#endif
