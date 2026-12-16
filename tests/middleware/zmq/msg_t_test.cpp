/*
 * Unit tests for ZMQ msg_t.
 */

#include <zmq/msg_t.h>

#include <catch.hpp>

using namespace zmq;

TEST_CASE("zmq msg_t enum values", "[zmq][middleware]")
{
    REQUIRE(static_cast<uint32_t>(msg_t::INVALID) == 0);
    REQUIRE(static_cast<uint32_t>(msg_t::SUBSCRIBE_REQ) == 1);
    REQUIRE(static_cast<uint32_t>(msg_t::SUBSCRIBE_RSP) == 2);
    REQUIRE(static_cast<uint32_t>(msg_t::MARKET_DATA) == 3);
}

TEST_CASE("zmq md_t enum values", "[zmq][middleware]")
{
    REQUIRE(static_cast<uint32_t>(md_t::L2_DATA_ALL) == 0);
    REQUIRE(static_cast<uint32_t>(md_t::L1_SNAPSHOT) == 1);
    REQUIRE(static_cast<uint32_t>(md_t::L2_SNAPSHOT) == 2);
    REQUIRE(static_cast<uint32_t>(md_t::L2_BEST_ORDER) == 4);
    REQUIRE(static_cast<uint32_t>(md_t::L2_TRADE) == 8);
    REQUIRE(static_cast<uint32_t>(md_t::L2_ORDER) == 10);
}

TEST_CASE("zmq msg_t distinct wire values", "[zmq][middleware]")
{
    REQUIRE(msg_t::INVALID != msg_t::SUBSCRIBE_REQ);
    REQUIRE(msg_t::SUBSCRIBE_REQ != msg_t::SUBSCRIBE_RSP);
    REQUIRE(msg_t::SUBSCRIBE_RSP != msg_t::MARKET_DATA);
}
