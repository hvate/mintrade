/*
 * Unit tests for CTP td order ref mapping.
 */

#include <catch.hpp>

#include "ploutus/exchange/ftdc/td_exchange_imp_t.h"

using ploutus::exchange::ftdc::parse_order_ref_id;

TEST_CASE("CTP OrderRef parse_order_ref_id decimal", "[adapter][ctp][orderref]")
{
    REQUIRE(parse_order_ref_id("         1") == 1u);
    REQUIRE(parse_order_ref_id("        10") == 10u);
    REQUIRE(parse_order_ref_id("        42") == 42u);
    REQUIRE(parse_order_ref_id("       255") == 255u);
    REQUIRE(parse_order_ref_id("   ") == 0u);
}

TEST_CASE("CTP OrderRef hex mismatch guard", "[adapter][ctp][orderref]")
{
    // 十进制 10 必须不是旧版 stoull(..., 16) 的 0x10=16
    REQUIRE(parse_order_ref_id("        10") != 16u);
}
