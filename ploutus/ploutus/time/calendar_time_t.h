/* 2014 Zhenyu Wu
 * All rights reserved.
 */
#ifndef __PLOUTUS_TIME_CALENDAR_TIME_T__
#define __PLOUTUS_TIME_CALENDAR_TIME_T__

#include <ctime>
#include <string>
#include <chrono>

namespace ploutus
{
    namespace time
    {
        class calendar_time_t
        {
            private:
                typedef std::chrono::time_point<
                    std::chrono::high_resolution_clock,
                    std::chrono::nanoseconds> tp_t;
            public:
                calendar_time_t() = default;
                calendar_time_t(const std::string & date, const std::string & time);
                explicit calendar_time_t(const std::string & str);
                static uint64_t sec2nano(uint64_t sec);
                static calendar_time_t local_time();
                static calendar_time_t from_nano_since_epoch(uint64_t nano);
                operator std::string() const;
                std::string date_str() const;
                std::string time_str() const;
                uint64_t nano_since_epoch() const;
                uint32_t nano_in_day() const;
                friend bool operator == (
                        const calendar_time_t & t1,
                        const calendar_time_t & t2)
                {
                    return t1 == t2;
                }
                friend bool operator < (
                        const calendar_time_t & t1,
                        const calendar_time_t & t2)
                {
                    return t1 < t2;
                }
                friend bool operator > (
                        const calendar_time_t & t1,
                        const calendar_time_t & t2)
                {
                    return t1 < t2;
                }
            private:
                calendar_time_t(const tp_t & t);
                std::chrono::nanoseconds duration_since_epoch() const;
            private:
                tp_t tp_;
        };
    }
}

#endif
