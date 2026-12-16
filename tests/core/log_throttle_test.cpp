/*
 * Tests for ploutus::log::log_throttle_t and ploutus::log::instance_tag.
 */
#include <ploutus/log/log_throttle_t.h>
#include <ploutus/log/logger_t.h>

#include <catch.hpp>
#include <chrono>
#include <string>
#include <utility>

using ploutus::log::log_throttle_t;
using std::chrono::seconds;
using std::chrono::milliseconds;

TEST_CASE("log_throttle_t lets the first line through and counts the suppressed ones", "[log][log_throttle]")
{
    log_throttle_t<std::pair<std::string, int>> throttle(seconds(10));
    const auto start = std::chrono::steady_clock::time_point{} + seconds(100);
    uint64_t suppressed = 99;

    REQUIRE(throttle.allow({ "rb2705", 7 }, start, suppressed));
    CHECK(suppressed == 0u);

    // 间隔内的都压掉
    CHECK_FALSE(throttle.allow({ "rb2705", 7 }, start + seconds(1), suppressed));
    CHECK_FALSE(throttle.allow({ "rb2705", 7 }, start + milliseconds(9999), suppressed));

    // 过了间隔照打，带出压掉的 2 条，并重新计数
    REQUIRE(throttle.allow({ "rb2705", 7 }, start + seconds(10), suppressed));
    CHECK(suppressed == 2u);
    CHECK_FALSE(throttle.allow({ "rb2705", 7 }, start + seconds(11), suppressed));
    REQUIRE(throttle.allow({ "rb2705", 7 }, start + seconds(25), suppressed));
    CHECK(suppressed == 1u);
}

TEST_CASE("log_throttle_t keeps keys apart", "[log][log_throttle]")
{
    log_throttle_t<std::pair<std::string, int>> throttle(seconds(10));
    const auto now = std::chrono::steady_clock::time_point{} + seconds(100);
    uint64_t suppressed = 0;

    REQUIRE(throttle.allow({ "rb2705", 7 }, now, suppressed));
    // 同合约换原因、同原因换合约都各自照打
    CHECK(throttle.allow({ "rb2705", 6 }, now, suppressed));
    CHECK(throttle.allow({ "hc2705", 7 }, now, suppressed));
    CHECK_FALSE(throttle.allow({ "rb2705", 7 }, now, suppressed));
}

TEST_CASE("instance_tag puts the instance name into the module tag", "[log][log_throttle]")
{
    CHECK(ploutus::log::instance_tag("trade_server", "") == "[trade_server]");
    CHECK(ploutus::log::instance_tag("trade_server", "account_a") == "[trade_server:account_a]");
}
