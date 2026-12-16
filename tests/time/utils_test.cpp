/*
 * 2026 Hvate
 * All rights reserved.
 *
 * utils_test — time/utils.h 单测：str2nano、nano_in_day 的 6 点规则。
 */

#include <ploutus/time/utils.h>

#include <catch.hpp>

using namespace ploutus::time;

TEST_CASE("time utils str2nano", "[utils]")
{
    SECTION("empty string returns zero")
    {
        REQUIRE(str2nano("") == 0);
    }

    SECTION("HH:MM without seconds")
    {
        REQUIRE(str2nano("09:00") == 9ULL * 3600 * sec_to_nano);
        REQUIRE(str2nano("21:30") == (21ULL * 3600 + 30 * 60) * sec_to_nano);
    }

    SECTION("HH:MM:SS")
    {
        REQUIRE(str2nano("09:00:00") == 9ULL * 3600 * sec_to_nano);
        REQUIRE(str2nano("09:15:30") == (9ULL * 3600 + 15 * 60 + 30) * sec_to_nano);
    }

    SECTION("before 6AM extended by 24 hours")
    {
        const uint64_t one_am = str2nano("01:00");
        const uint64_t nine_am = str2nano("09:00");
        REQUIRE(one_am == nine_am + 16ULL * 3600 * sec_to_nano);
    }
}

TEST_CASE("time utils nano_in_day 6AM rule", "[utils]")
{
    SECTION("09:00 unchanged")
    {
        const uint64_t nine = 9ULL * 3600 * sec_to_nano;
        REQUIRE(nano_in_day(nine) == nine);
    }

    SECTION("01:00 extended to 25:00")
    {
        const uint64_t one_am = 1ULL * 3600 * sec_to_nano;
        REQUIRE(nano_in_day(one_am) == one_am + nano_per_day);
    }

    SECTION("epoch timestamp uses modulo then 6AM rule")
    {
        const uint64_t nano = calendar_time_t("20170305T00:30:00").nano_since_epoch();
        const uint64_t half_past_midnight = (30 * 60) * sec_to_nano;
        REQUIRE(nano_in_day(nano) == half_past_midnight + nano_per_day);
    }
}

TEST_CASE("time utils clock_nano_to_string", "[utils]")
{
    SECTION("09:00:00 day time")
    {
        REQUIRE(clock_nano_to_string(str2nano("09:00:00")) == "9:00:00");
    }

    SECTION("01:00 overnight renders as 25:00:00")
    {
        REQUIRE(clock_nano_to_string(str2nano("01:00")) == "25:00:00");
    }

    SECTION("21:00 night session start")
    {
        REQUIRE(clock_nano_to_string(str2nano("21:00")) == "21:00:00");
    }
}
