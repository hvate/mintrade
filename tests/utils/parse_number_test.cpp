/*
 * Tests for ploutus::utils::parse_* strict number parsing.
 */
#include <ploutus/utils/parse_number.h>

#include <catch.hpp>
#include <stdexcept>
#include <string>

using namespace ploutus::utils;

TEST_CASE("parse_double accepts plain numbers with surrounding blanks", "[utils][parse_number]")
{
    REQUIRE(parse_double("3200.5", "f") == 3200.5);
    REQUIRE(parse_double(" -1e2\t", "f") == -100.0);
    REQUIRE(parse_int64("42", "f") == 42);
    REQUIRE(parse_int(" -7 ", "f") == -7);
    REQUIRE(parse_uint64("18446744073709551615", "f") == 18446744073709551615ULL);
}

TEST_CASE("parse_* rejects garbage that std::sto* would partially accept", "[utils][parse_number]")
{
    REQUIRE_THROWS_AS(parse_double("12abc", "f"), const std::invalid_argument&);
    REQUIRE_THROWS_AS(parse_double("", "f"), const std::invalid_argument&);
    REQUIRE_THROWS_AS(parse_double("nan", "f"), const std::invalid_argument&);
    REQUIRE_THROWS_AS(parse_double("1e999", "f"), const std::invalid_argument&);
    REQUIRE_THROWS_AS(parse_int64("5.5", "f"), const std::invalid_argument&);
    REQUIRE_THROWS_AS(parse_int("3000000000", "f"), const std::invalid_argument&);
    REQUIRE_THROWS_AS(parse_uint64("-1", "f"), const std::invalid_argument&);
}

TEST_CASE("parse_* error message names the field and the value", "[utils][parse_number]")
{
    try
    {
        parse_double("3x", "cond_trader rb1705 price_cond");
        FAIL("expected exception");
    }
    catch (const std::invalid_argument& e)
    {
        const std::string what = e.what();
        REQUIRE(what.find("cond_trader rb1705 price_cond") != std::string::npos);
        REQUIRE(what.find("'3x'") != std::string::npos);
    }
}
