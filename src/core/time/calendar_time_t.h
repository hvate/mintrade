/*
 * 2026 Hvate
 * All rights reserved.
 *
 * calendar_time_t — 本模块核心类型声明。
 */
#ifndef __PLOUTUS_TIME_CALENDAR_TIME_T__
#define __PLOUTUS_TIME_CALENDAR_TIME_T__

#include <time.h>
#include <string>
#include <chrono>

namespace ploutus
{
    namespace time
    {
        class calendar_time_t
        {
            private:
                typedef std::chrono::time_point<std::chrono::high_resolution_clock, std::chrono::nanoseconds> tp_t;

            public:
                calendar_time_t() = default;
                /**
                 * "YYYYMMDDTHH:MM:SS[.小数]"，按本地时区换算。规整格式直接按字符解析，当天 0 点的
                 * mktime 结果每个线程缓存；其余写法交给 get_time，两条路结果逐位一致。
                 */
                explicit calendar_time_t(const std::string& str);
                /** 日期 "YYYYMMDD" + 时间 "HH:MM:SS[.小数]"，同上（行情交易所时间走这里）。 */
                calendar_time_t(const std::string& date, const std::string& time);

                operator std::string() const;
                std::string date_str() const;
                std::string time_str() const;
                uint32_t nano_in_day() const;
                uint64_t nano_since_epoch() const;
                static calendar_time_t local_time();
                static uint64_t sec2nano(uint64_t sec);
                static calendar_time_t from_nano_since_epoch(uint64_t nano);

                friend bool operator <(const calendar_time_t& t1, const calendar_time_t& t2)
                {
                    return t1.tp_ < t2.tp_;
                }

                friend bool operator >(const calendar_time_t& t1, const calendar_time_t& t2)
                {
                    return t1.tp_ > t2.tp_;
                }

                friend bool operator ==(const calendar_time_t& t1, const calendar_time_t& t2)
                {
                    return t1.tp_ == t2.tp_;
                }

                friend bool operator !=(const calendar_time_t& t1, const calendar_time_t& t2)
                {
                    return t1.tp_ != t2.tp_;
                }

                friend bool operator <=(const calendar_time_t& t1, const calendar_time_t& t2)
                {
                    return t1.tp_ <= t2.tp_;
                }

                friend bool operator >=(const calendar_time_t& t1, const calendar_time_t& t2)
                {
                    return t1.tp_ >= t2.tp_;
                }

            private:
                calendar_time_t(const tp_t& t);
                std::chrono::nanoseconds duration_since_epoch() const;

            private:
                tp_t tp_;
        };
    }
}
#endif
