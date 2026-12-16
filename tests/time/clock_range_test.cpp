/*
 * 2026 Hvate
 * All rights reserved.
 *
 * clock_range_test — clock_range_t 单测：区间判定、跨零点夜盘、非法区间、性能（隐藏）。
 */

#include <ploutus/time/clock_range_t.h>
#include <ploutus/time/calendar_time_t.h>

#include <catch.hpp>
#include <iostream>
#include <numeric>

using namespace ploutus::time;

namespace
{
    void profile1(uint64_t& max, double& avg)
    {
        std::vector<uint64_t> perf;
        perf.resize(100000);

        auto cur_time = calendar_time_t("20170304T09:15:00.000");
        clock_range_t range("09:00:00", "10:00:00");

        for (size_t i = 0; i < perf.size(); ++i)
        {
            auto last = calendar_time_t::local_time().nano_since_epoch();
            range.is_within(cur_time.nano_since_epoch());
            auto cur = calendar_time_t::local_time().nano_since_epoch();
            perf[i] = cur - last;
            last = cur;
        }

        max = *std::max_element(perf.begin(), perf.end());
        avg = std::accumulate(perf.begin(), perf.end(), 0.0) / perf.size();
    }

} // namespace

TEST_CASE("clock_range_test", "[clock_range_t]")
{
    clock_range_t range("09:00:00", "10:00:00");
    REQUIRE(range.get_start() == 32400000000000ULL);
    REQUIRE(range.get_end() == 36000000000000ULL);

    REQUIRE(range.is_within(calendar_time_t("20161211T09:15:00").nano_since_epoch()) == true);
    REQUIRE(range.is_within(calendar_time_t("20180507T10:15:00").nano_since_epoch()) == false);
}

TEST_CASE("clock_range set_range", "[clock_range_t]")
{
    SECTION("valid day range via set_range")
    {
        clock_range_t range("00:00:00", "00:00:00");
        range.set_range("09:00:00", "15:00:00");
        REQUIRE(range.get_start() == 32400000000000ULL);
        REQUIRE(range.get_end() == 54000000000000ULL);
        REQUIRE(range.is_within(calendar_time_t("20170304T10:00:00").nano_since_epoch()) == true);
        REQUIRE(range.is_within(calendar_time_t("20170304T16:00:00").nano_since_epoch()) == false);
    }

    SECTION("overnight envelope via set_range")
    {
        clock_range_t range("00:00:00", "00:00:00");
        range.set_range("21:00", "02:30");
        REQUIRE(range.is_within(calendar_time_t("20170304T22:00:00").nano_since_epoch()) == true);
        REQUIRE(range.is_within(calendar_time_t("20170305T01:00:00").nano_since_epoch()) == true);
        REQUIRE(range.is_within(calendar_time_t("20170304T15:00:00").nano_since_epoch()) == false);
    }

    SECTION("overnight session range 21:00-01:00 is_within")
    {
        clock_range_t range("21:00", "01:00");
        REQUIRE(range.is_within(calendar_time_t("20170304T22:00:00").nano_since_epoch()) == true);
        REQUIRE(range.is_within(calendar_time_t("20170305T00:30:00").nano_since_epoch()) == true);
        REQUIRE(range.is_within(calendar_time_t("20170304T02:00:00").nano_since_epoch()) == false);
    }

    SECTION("invalid range via set_range leaves values unchanged")
    {
        clock_range_t range("09:00:00", "15:00:00");
        const uint64_t orig_start = range.get_start();
        const uint64_t orig_end = range.get_end();
        range.set_range("15:00:00", "09:00:00");
        REQUIRE(range.get_start() == orig_start);
        REQUIRE(range.get_end() == orig_end);
    }
}

TEST_CASE("clock_range invalid constructor", "[clock_range_t]")
{
    SECTION("two-arg constructor with invalid range defaults to zero")
    {
        clock_range_t range("15:00", "09:00");
        REQUIRE(range.get_start() == 0);
        REQUIRE(range.get_end() == 0);
    }

    SECTION("start_end constructor with invalid range defaults to zero")
    {
        clock_range_t range("15:00-09:00");
        REQUIRE(range.get_start() == 0);
        REQUIRE(range.get_end() == 0);
    }
}

TEST_CASE("clock_range is_after is_before overnight", "[clock_range_t]")
{
    clock_range_t range("21:00", "01:00");

    SECTION("is_within overnight span")
    {
        REQUIRE(range.is_within(calendar_time_t("20170304T22:00:00").nano_since_epoch()) == true);
        REQUIRE(range.is_within(calendar_time_t("20170305T00:30:00").nano_since_epoch()) == true);
    }

    SECTION("is_before start and is_after end")
    {
        REQUIRE(range.is_before(calendar_time_t("20170304T20:00:00").nano_since_epoch()) == true);
        REQUIRE(range.is_before(calendar_time_t("20170304T22:00:00").nano_since_epoch()) == false);
        REQUIRE(range.is_before(calendar_time_t("20170304T15:00:00").nano_since_epoch()) == true);

        REQUIRE(range.is_after(calendar_time_t("20170305T01:30:00").nano_since_epoch()) == true);
        REQUIRE(range.is_after(calendar_time_t("20170305T02:00:00").nano_since_epoch()) == true);
        REQUIRE(range.is_after(calendar_time_t("20170305T00:30:00").nano_since_epoch()) == false);
    }
}

TEST_CASE("time_range performance", "[hide][time_range_perf]")
{
    uint64_t max1;
    double avg1;
    profile1(max1, avg1);
    std::cout << "max/avg time_range cost(using uint64): " << max1 << '/'<< avg1 << "ns" << std::endl;
}
