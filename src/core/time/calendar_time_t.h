/*
 * 2026 Hvate
 * All rights reserved.
 *
 * calendar_time_t — 日历时刻（本地时区），纳秒精度：字符串解析、格式化，与「本地 1970-01-01 0 点起的纳秒数」互转。
 */
#ifndef __PLOUTUS_TIME_CALENDAR_TIME_T__
#define __PLOUTUS_TIME_CALENDAR_TIME_T__

#include <time.h>
#include <string>
#include <chrono>
#include <cstdint>

namespace ploutus
{
    namespace time
    {
        /*
         * 日历时刻。nano_since_epoch() 的原点是本地时区的 1970-01-01 0 点，所以对一天取余就是本地钟点
         * （utils.h 的 nano_in_day 等都按这个算）。
         */
        class calendar_time_t
        {
            private:
                typedef std::chrono::time_point<std::chrono::high_resolution_clock, std::chrono::nanoseconds> tp_t;

            public:
                calendar_time_t() = default;

                /*
                 * 解析 "YYYYMMDDTHH:MM:SS[.小数]"，按本地时区换算。
                 * 规整格式直接按字符解析，当天 0 点的 mktime 结果每个线程缓存；其余写法交给 get_time，两条路结果逐位一致。
                 */
                explicit calendar_time_t(const std::string& str);

                /* 日期 "YYYYMMDD" + 时间 "HH:MM:SS[.小数]"，规则同上（行情的交易所时间走这里）。 */
                calendar_time_t(const std::string& date, const std::string& time);

                /* "YYYYMMDDTHH:MM:SS.ffffff"，小数截到微秒。 */
                operator std::string() const;

                /* "YYYYMMDD"。 */
                std::string date_str() const;

                /* "HH:MM:SS.ffffff"，小数截到微秒。 */
                std::string time_str() const;

                /* 当天 0 点（本地）起的纳秒数。 */
                uint64_t nano_in_day() const;

                /* 本地 1970-01-01 0 点起的纳秒数。 */
                uint64_t nano_since_epoch() const;

                /* 当前时刻。 */
                static calendar_time_t local_time();

                /* 秒 → 纳秒。 */
                static uint64_t sec2nano(uint64_t sec);

                /* nano_since_epoch() 的逆运算。 */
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
                tp_t tp_;  // 时刻（high_resolution_clock 的时间点）
        };
    }
}

#endif
