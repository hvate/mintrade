/*
 * 2026 Hvate
 * All rights reserved.
 *
 * time_test — calendar_time_t 单测：构造、格式化、比较，解析 / 格式化与 get_time / put_time 逐位一致，性能（隐藏）。
 */

#include "db/entry_i.h"

#include <ploutus/time/calendar_time_t.h>

#include <catch.hpp>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <random>
#include <sstream>
#include <utility>
#include <vector>

using ploutus::db::entry_i;
using namespace ploutus::time;

namespace
{
    struct test_entry_t : entry_i
    {
        using entry_i::entry_i;
        void do_emit(ploutus::i::serializer_i&) const override {}
        void do_absorb(ploutus::i::deserializer_i&) override {}
    };

    template<typename TIME>
    void profile_time(uint64_t& max, double& avg)
    {
        auto last = TIME::local_time().nano_since_epoch();
        std::vector<uint64_t> perf(100000);
        for (size_t i = 0; i < perf.size(); ++i)
        {
            auto cur = TIME::local_time().nano_since_epoch();
            perf[i] = cur - last;
            last = cur;
        }

        max = *std::max_element(perf.begin(), perf.end());
        avg = std::accumulate(perf.begin(), perf.end(), 0.0) / perf.size();
    }

    template<typename TIME>
    void profile_from_nano(uint64_t& max, double& avg)
    {
        std::vector<uint64_t> perf(100000);
        for (size_t i = 0; i < perf.size(); ++i)
        {
            auto last = calendar_time_t::local_time().nano_since_epoch();
            TIME::from_nano_since_epoch(111111111);
            auto cur = calendar_time_t::local_time().nano_since_epoch();
            perf[i] = cur - last;
            last = cur;
        }

        max = *std::max_element(perf.begin(), perf.end());
        avg = std::accumulate(perf.begin(), perf.end(), 0.0) / perf.size();
    }

    template<typename TIME>
    void profile_string(uint64_t& max, double& avg)
    {
        std::vector<uint64_t> perf(100000);
        for (size_t i = 0; i < perf.size(); ++i)
        {
            auto last = calendar_time_t::local_time().nano_since_epoch();
            std::string(TIME::local_time());
            auto cur = calendar_time_t::local_time().nano_since_epoch();
            perf[i] = cur - last;
            last = cur;
        }

        max = *std::max_element(perf.begin(), perf.end());
        avg = std::accumulate(perf.begin(), perf.end(), 0.0) / perf.size();
    }

    // 解析行情时间：日期 + "HH:MM:SS.mmm"，以及整串 "YYYYMMDDTHH:MM:SS.mmm"
    void profile_parse(double& avg_pair, double& avg_str)
    {
        const size_t n = 200000;
        uint64_t sink = 0;
        auto begin = calendar_time_t::local_time().nano_since_epoch();
        for (size_t i = 0; i < n; ++i)
        {
            sink += calendar_time_t("20170302", "23:40:00.456").nano_since_epoch();
        }
        auto end = calendar_time_t::local_time().nano_since_epoch();
        avg_pair = static_cast<double>(end - begin) / n;

        begin = calendar_time_t::local_time().nano_since_epoch();
        for (size_t i = 0; i < n; ++i)
        {
            sink += calendar_time_t("20170302T23:40:00.456").nano_since_epoch();
        }
        end = calendar_time_t::local_time().nano_since_epoch();
        avg_str = static_cast<double>(end - begin) / n;
        REQUIRE(sink != 0);
    }
} // namespace

TEST_CASE("calendar_time_t test", "[calendar]")
{
    calendar_time_t time("20170302T23:40:00.456");
    calendar_time_t time2("20170302", "23:40:00.456");
    calendar_time_t roundtrip = calendar_time_t::from_nano_since_epoch(time.nano_since_epoch());

    SECTION("constructors section")
    {
        REQUIRE(time.nano_since_epoch() == time2.nano_since_epoch());
        REQUIRE(roundtrip.nano_since_epoch() == time.nano_since_epoch());
    }

    SECTION("string function section")
    {
        REQUIRE(std::string(time) == "20170302T23:40:00.456000");
        REQUIRE(time.date_str() == "20170302");
        REQUIRE(time.time_str() == "23:40:00.456000");
    }

    SECTION("local_time section")
    {
        auto t1 = calendar_time_t::local_time().nano_since_epoch();
        auto t2 = calendar_time_t::local_time().nano_since_epoch();
        REQUIRE(t1 <= t2);
    }

    SECTION("comparison operators section")
    {
        calendar_time_t t_a("20170302T23:40:00.456");
        calendar_time_t t_b("20170302", "23:40:00.456");
        calendar_time_t early("20170302T23:40:00.456");
        calendar_time_t late("20170303T23:40:00.456");
        calendar_time_t t0("20170302T23:40:00.456");
        calendar_time_t t1("20170302T23:40:01.456");
        calendar_time_t roundtrip = calendar_time_t::from_nano_since_epoch(t_a.nano_since_epoch());

        REQUIRE(t_a == t_b);
        REQUIRE_FALSE(t_a < t_b);
        REQUIRE_FALSE(t_a > t_b);

        REQUIRE(early < late);
        REQUIRE(late > early);
        REQUIRE_FALSE(early == late);

        REQUIRE(t0 < t1);
        REQUIRE(t1 > t0);
        REQUIRE_FALSE(t0 == t1);

        REQUIRE(t_a == roundtrip);
    }

    SECTION("entry_i time equality section")
    {
        using ploutus::db::entry_i;
        calendar_time_t t1("20170302T23:40:00.456");
        calendar_time_t t2("20170302", "23:40:00.456");
        calendar_time_t t3("20170302T23:40:01.456");
        test_entry_t e1(t1), e2(t2), e3(t3);

        REQUIRE(e1 == e2);
        REQUIRE_FALSE(e1 == e3);
    }
}

namespace
{
    // 改成按字符解析之前的算法：get_time + 小数按 double 读 + mktime。逐位对比用
    std::chrono::system_clock::time_point reference_parse(const std::string& str)
    {
        std::tm tm = {};
        double frac = {};
        std::istringstream iss(str);
        iss >> std::get_time(&tm, "%Y%m%dT%H:%M:%S") >> frac;
        return std::chrono::system_clock::from_time_t(std::mktime(&tm))
            + std::chrono::nanoseconds(static_cast<uint64_t>(frac * 1000000000ULL));
    }

    uint64_t reference_nano(const std::string& str)
    {
        return static_cast<uint64_t>((reference_parse(str) - reference_parse("19700101T00:00:00")).count());
    }

    void check_same_as_reference(const std::string& date, const std::string& time)
    {
        INFO("date=\"" << date << "\" time=\"" << time << "\"");
        const uint64_t expected = reference_nano(date + "T" + time);
        CHECK(calendar_time_t(date + "T" + time).nano_since_epoch() == expected);
        CHECK(calendar_time_t(date, time).nano_since_epoch() == expected);
    }

    std::string two_digits(int v)
    {
        return std::string(1, static_cast<char>('0' + v / 10)) + static_cast<char>('0' + v % 10);
    }

    // 格式化的参照：原点起的纳秒数按 UTC 拆成年月日时分秒（和 calendar_time_t 的「本地原点起算」同一套拆法），
    // 再用原来的 put_time + 6 位微秒写出来
    std::string reference_format(uint64_t ns, const char* fmt, bool with_micros)
    {
        const time_t secs = static_cast<time_t>(ns / 1000000000ULL);
        std::tm tm = {};
        gmtime_r(&secs, &tm);
        std::ostringstream oss;
        oss << std::put_time(&tm, fmt);
        if (with_micros) oss << "." << std::setw(6) << std::setfill('0') << (ns % 1000000000ULL) / 1000;
        return oss.str();
    }

    void check_format(uint64_t ns)
    {
        const auto t = calendar_time_t::from_nano_since_epoch(ns);
        INFO("ns=" << ns);
        REQUIRE(std::string(t) == reference_format(ns, "%Y%m%dT%H:%M:%S", true));
        REQUIRE(t.date_str() == reference_format(ns, "%Y%m%d", false));
        REQUIRE(t.time_str() == reference_format(ns, "%H:%M:%S", true));
        REQUIRE(t.nano_in_day() == ns % (86400ULL * 1000000000ULL));
    }
} // namespace

TEST_CASE("calendar_time_t parsing matches get_time + mktime bit for bit", "[calendar]")
{
    SECTION("well-formed dates and times, 0 to 15 fraction digits")
    {
        std::mt19937 rng(20261213);
        const int fraction_digits[] = { 0, 1, 2, 3, 6, 9, 12, 15 };
        for (int i = 0; i < 20000; ++i)
        {
            const int year = std::uniform_int_distribution<int>(1970, 2099)(rng);
            const int month = std::uniform_int_distribution<int>(1, 12)(rng);
            const int day = std::uniform_int_distribution<int>(1, 31)(rng);   // 含 2 月 30 日这种，交给 mktime 进位
            const int hour = std::uniform_int_distribution<int>(0, 23)(rng);
            const int minute = std::uniform_int_distribution<int>(0, 59)(rng);
            const int second = std::uniform_int_distribution<int>(0, 59)(rng);
            const int digits = fraction_digits[std::uniform_int_distribution<int>(0, 7)(rng)];

            std::string time = two_digits(hour) + ":" + two_digits(minute) + ":" + two_digits(second);
            if (digits > 0)
            {
                time += '.';
                for (int d = 0; d < digits; ++d)
                {
                    time += static_cast<char>('0' + std::uniform_int_distribution<int>(0, 9)(rng));
                }
            }
            check_same_as_reference(std::to_string(year) + two_digits(month) + two_digits(day), time);
        }
    }

    SECTION("daylight saving switch days and the unix epoch")
    {
        const std::vector<std::pair<std::string, std::string>> cases = {
            { "20160313", "01:30:00" }, { "20160313", "02:30:00" }, { "20160313", "03:30:00.5" },
            { "20161106", "01:30:00" }, { "20161106", "12:00:00.001" },
            { "20160327", "01:30:00" }, { "20161030", "01:30:00" },
            { "19880601", "12:00:00" }, { "19700101", "00:00:00" }, { "19700101", "08:00:00.000001" },
        };
        for (const auto& c : cases)
        {
            check_same_as_reference(c.first, c.second);
        }
    }

    SECTION("irregular input falls back to get_time with the same result")
    {
        const std::vector<std::pair<std::string, std::string>> cases = {
            { "20161111", "9:30:00" }, { "20161111", "09:30:00." }, { "20161111", "09:30:00.5e3" },
            { "20161111", "24:00:00" }, { "20161111", "09:60:00" }, { "20161111", "09:30:60" },
            { "20161311", "09:30:00" }, { "2016111", "09:30:00" }, { "20161111", "09:30:00.1234567890123456" },
            { "20161111", " 09:30:00" }, { "20161111", "09:30:00 " }, { "20161111", "09:30" },
            { "19691231", "23:59:59" }, { "", "" },
        };
        for (const auto& c : cases)
        {
            check_same_as_reference(c.first, c.second);
        }
    }
}

TEST_CASE("calendar_time_t formatting matches put_time bit for bit", "[calendar]")
{
    SECTION("random instants from 1970 to 2100")
    {
        std::mt19937_64 rng(20261213);
        std::uniform_int_distribution<uint64_t> instant(0, 4102444800ULL * 1000000000ULL);
        for (int i = 0; i < 20000; ++i)
        {
            check_format(instant(rng));
        }
    }

    SECTION("edges of a second, a day and the epoch")
    {
        const uint64_t day = 86400ULL * 1000000000ULL;
        const std::vector<uint64_t> cases = {
            0, 1, 999, 1000, 999999999, 1000000000,
            day - 1, day, day + 1,
            17000 * day + 15 * 3600ULL * 1000000000ULL + 999999999,   // 下午：当天纳秒数超过 32 位
            4102444799ULL * 1000000000ULL + 999999999,
        };
        for (const auto ns : cases)
        {
            check_format(ns);
        }
    }

    SECTION("parsed instant formats back to the same text")
    {
        const calendar_time_t t("20170302T23:40:00.456789");
        REQUIRE(std::string(t) == "20170302T23:40:00.456789");
        REQUIRE(t.nano_in_day() == (23 * 3600ULL + 40 * 60) * 1000000000ULL + 456789000ULL);
    }
}

TEST_CASE("calendar_time_t performance", "[hide][perf]")
{
    uint64_t max1 = 0;
    double avg1 = 0;
    profile_time<calendar_time_t>(max1, avg1);
    std::cout << "max/avg local_time is " << max1 << '/' << avg1 << "ns" << std::endl;
    profile_from_nano<calendar_time_t>(max1, avg1);
    std::cout << "max/avg from_nano is " << max1 << '/' << avg1 << "ns" << std::endl;
    profile_string<calendar_time_t>(max1, avg1);
    std::cout << "max/avg time to string is " << max1 << '/' << avg1 << "ns" << std::endl;
    double avg_pair = 0;
    double avg_str = 0;
    profile_parse(avg_pair, avg_str);
    std::cout << "avg parse date+time is " << avg_pair << "ns, parse string is " << avg_str << "ns" << std::endl;
}
