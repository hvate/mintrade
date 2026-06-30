/*
 * Unit tests for ploutus::time::trading_hours_t.
 */

#include <ploutus/time/trading_hours_t.h>
#include <ploutus/time/calendar_time_t.h>
#include <ploutus/time/utils.h>

#include <catch.hpp>

using namespace ploutus::time;

namespace
{
    uint64_t at(const char* ts)
    {
        return calendar_time_t(ts).nano_since_epoch();
    }

} // namespace

TEST_CASE("trading_hours day/night session classification", "[trading_hours]")
{
    trading_hours_t hours;

    SECTION("typical commodity day sessions")
    {
        hours.set_trading_hours(
            {"09:00-10:15", "10:15-10:30", "13:30-15:00"},
            "09:00", "15:00");

        REQUIRE(hours.is_day_session(at("20170304T09:15:00")) == true);
        REQUIRE(hours.is_day_session(at("20170304T14:00:00")) == true);
        REQUIRE(hours.is_day_session(at("20170304T10:20:00")) == true);
        REQUIRE(hours.is_day_session(at("20170304T22:00:00")) == false);
    }

    SECTION("day boundary: start_hour >= 9 and end_hour <= 15")
    {
        hours.set_trading_hours({"08:59-09:00", "15:00-15:15"}, "08:59", "15:15");

        REQUIRE(hours.is_day_session(at("20170304T08:59:30")) == false);
        REQUIRE(hours.is_day_session(at("20170304T15:00:30")) == true);
    }

    SECTION("night session 21:00 overnight")
    {
        hours.set_trading_hours({"21:00-01:00"}, "21:00", "23:59");

        REQUIRE(hours.is_day_session(at("20170304T22:00:00")) == false);
        REQUIRE(hours.is_day_session(at("20170305T00:30:00")) == false);
        REQUIRE(hours.is_trading_hour(at("20170304T22:00:00")) == true);
        REQUIRE(hours.is_trading_hour(at("20170305T00:30:00")) == true);
    }

    SECTION("day sessions envelope unchanged")
    {
        hours.set_trading_hours({"09:00-11:30", "13:30-15:00"}, "09:00", "15:00");

        REQUIRE(hours.is_trading_hour(at("20170304T10:00:00")) == true);
        REQUIRE(hours.is_trading_hour(at("20170304T14:00:00")) == true);
        REQUIRE(hours.is_trading_hour(at("20170304T08:00:00")) == false);
        REQUIRE(hours.is_trading_hour(at("20170304T16:00:00")) == false);
    }

    SECTION("evening gap 20:59 is night bucket")
    {
        hours.set_trading_hours({"20:59-21:00"}, "20:59", "21:00");

        REQUIRE(hours.is_day_session(at("20170304T20:59:30")) == false);
    }

    SECTION("mixed day and night sessions")
    {
        hours.set_trading_hours(
            {"09:00-11:30", "13:30-15:00", "21:00-23:00"},
            "09:00", "23:00");

        REQUIRE(hours.is_day_session(at("20170304T10:00:00")) == true);
        REQUIRE(hours.is_day_session(at("20170304T14:00:00")) == true);
        REQUIRE(hours.is_day_session(at("20170304T22:00:00")) == false);
    }
}

TEST_CASE("trading_hours envelope auto-expand", "[trading_hours]")
{
    trading_hours_t hours;

    SECTION("narrow envelope expanded to cover overnight session end")
    {
        hours.set_trading_hours({"21:00-01:00"}, "21:00", "23:59");

        REQUIRE(hours.get_stime() == str2nano("21:00"));
        REQUIRE(hours.get_etime() == str2nano("01:00"));
        REQUIRE(hours.is_trading_hour(at("20170304T22:00:00")) == true);
        REQUIRE(hours.is_trading_hour(at("20170305T00:30:00")) == true);
        REQUIRE(hours.is_trading_hour(at("20170304T02:00:00")) == false);
    }

    SECTION("re-init clears previous sessions and envelope")
    {
        hours.set_trading_hours({"21:00-01:00"}, "21:00", "23:59");
        hours.set_trading_hours({"09:00-11:30", "13:30-15:00"}, "09:00", "15:00");

        REQUIRE(hours.get_stime() == str2nano("09:00"));
        REQUIRE(hours.get_etime() == str2nano("15:00"));
        REQUIRE(hours.is_trading_hour(at("20170305T00:30:00")) == false);
        REQUIRE(hours.is_trading_hour(at("20170304T10:00:00")) == true);
    }
}

TEST_CASE("trading_hours is_force_close", "[trading_hours]")
{
    trading_hours_t hours;

    SECTION("day session close flat window from session end")
    {
        hours.set_trading_hours(
            {"09:00-11:30", "13:30-15:00"},
            "09:00", "15:00",
            300);

        REQUIRE(hours.is_force_close(at("20170304T11:24:00")) == false);
        REQUIRE(hours.is_force_close(at("20170304T11:26:00")) == true);
        REQUIRE(hours.is_force_close(at("20170304T11:30:00")) == true);
        REQUIRE(hours.is_force_close(at("20170304T14:54:00")) == false);
        REQUIRE(hours.is_force_close(at("20170304T14:56:00")) == true);
        REQUIRE(hours.is_force_close(at("20170304T15:00:00")) == true);
    }

    SECTION("overnight flat at 01:00 with offset")
    {
        hours.set_trading_hours(
            {"21:00-01:00"},
            "21:00", "01:00",
            {"01:00"},
            600);

        REQUIRE(hours.is_force_close(at("20170305T00:49:00")) == false);
        REQUIRE(hours.is_force_close(at("20170305T00:50:00")) == true);
        REQUIRE(hours.is_force_close(at("20170305T01:00:00")) == true);
        REQUIRE(hours.is_force_close(at("20170305T01:01:00")) == false);
    }

    SECTION("no force close when force_flat_seconds is zero")
    {
        hours.set_trading_hours({"09:00-15:00"}, "09:00", "15:00");

        REQUIRE(hours.is_force_close(at("20170304T15:00:00")) == false);
    }
}
