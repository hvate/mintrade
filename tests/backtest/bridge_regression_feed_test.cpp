/*
 * 2026 Hvate
 * All rights reserved.
 *
 * bridge::regression_host_t — feed/spit 行为单测（弱信号、链式因子、spit 消费语义）。
 */
#include "config_fake.h"
#include "regression_fixture.h"
#include "ploutus/backtest/bridge/regression_host_t.h"

#include <protobuf/order_t.pb.h>
#include <protobuf/signal_t.pb.h>
#include <protobuf/market_data_t.pb.h>

#include <catch.hpp>

using namespace ploutus::bridge;
using namespace ploutus::protobuf;
using namespace regression_test;
using fake::config_t;

namespace
{
    void feed_pb_md(regression_host_t& bridge,
                    const std::string& contract,
                    double bid,
                    double ask,
                    uint64_t exchange_ns)
    {
        market_data_t md;
        fill_pb_md(md, contract, bid, ask, exchange_ns);
        bridge.feed(msg_t::PUB_MKT, md.SerializeAsString());
    }

    void feed_pb_sig(regression_host_t& bridge,
                     const std::string& name,
                     double value,
                     uint64_t time)
    {
        signal_t sig;
        fill_pb_signal(sig, name, value, time);
        bridge.feed(msg_t::PUB_SIG, sig.SerializeAsString());
    }

    void feed_strong_smoke_tick(regression_host_t& bridge, uint64_t t_sig, uint64_t t_md)
    {
        feed_pb_sig(bridge, "rb_bv_DIFF_LINEAR_SHIFT_1s", 100.0, t_sig);
        feed_pb_sig(bridge, "rb_tv_TYPE_5s", 100.0, t_sig);
        feed_pb_md(bridge, "rb1705", 3200.0, 3210.0, t_md);
    }

} // namespace

TEST_CASE("bridge regression_host_t weak signal does not place order", "[bridge][regression][feed]")
{
    config_t::init_conf();
    regression_host_t bridge("regression.smoke");
    const uint64_t t_sig = session_exchange_ns(9, 30, 0);
    const uint64_t t_md = t_sig + 1000000000ULL;

    feed_pb_sig(bridge, "rb_bv_DIFF_LINEAR_SHIFT_1s", 0.01, t_sig);
    feed_pb_sig(bridge, "rb_tv_TYPE_5s", 0.01, t_sig);
    feed_pb_md(bridge, "rb1705", 3200.0, 3210.0, t_md);

    REQUIRE(bridge.spit().empty());
    REQUIRE_FALSE(bridge.is_stop());
}

TEST_CASE("bridge regression_host_t spit consumes recorded place order", "[bridge][regression][feed]")
{
    config_t::init_conf();
    regression_host_t bridge("regression.smoke");
    const uint64_t t_sig = session_exchange_ns(9, 30, 0);
    const uint64_t t_md = t_sig + 1000000000ULL;

    feed_strong_smoke_tick(bridge, t_sig, t_md);

    const std::string first = bridge.take_serialized_order();
    REQUIRE_FALSE(first.empty());
    REQUIRE(bridge.spit().empty());
}

TEST_CASE("bridge regression_host_t chained PUB_SIG via signal.more", "[bridge][regression][feed]")
{
    config_t::init_conf();
    regression_host_t bridge("regression.smoke");
    const uint64_t t_sig = session_exchange_ns(9, 30, 0);
    const uint64_t t_md = t_sig + 1000000000ULL;

    signal_t sig;
    fill_pb_signal(sig, "rb_bv_DIFF_LINEAR_SHIFT_1s", 100.0, t_sig);
    auto* more = sig.mutable_more();
    fill_pb_signal(*more, "rb_tv_TYPE_5s", 100.0, t_sig);
    bridge.feed(msg_t::PUB_SIG, sig.SerializeAsString());
    feed_pb_md(bridge, "rb1705", 3200.0, 3210.0, t_md);

    place_order_t place;
    REQUIRE(place.ParseFromString(bridge.spit()));
    REQUIRE(place.contract() == "rb1705");
    REQUIRE_FALSE(bridge.is_stop());
}

TEST_CASE("bridge regression_host_t market-only feed before signal does not crash", "[bridge][regression][feed]")
{
    config_t::init_conf();
    regression_host_t bridge("regression.smoke");
    const uint64_t t_md = session_exchange_ns(9, 30, 1);

    feed_pb_md(bridge, "rb1705", 3200.0, 3210.0, t_md);

    REQUIRE(bridge.spit().empty());
    REQUIRE_FALSE(bridge.is_stop());
}

TEST_CASE("bridge regression_host_t GFD auto fill after place without stop", "[bridge][regression][feed]")
{
    config_t::init_conf();
    regression_host_t bridge("regression.smoke");
    const uint64_t t_sig = session_exchange_ns(9, 30, 0);
    const uint64_t t_md = t_sig + 1000000000ULL;

    feed_strong_smoke_tick(bridge, t_sig, t_md);

    place_order_t place;
    REQUIRE(place.ParseFromString(bridge.spit()));
    REQUIRE(place.contract() == "rb1705");
    REQUIRE(place.time_condition() == place_order_t::GFD);
    REQUIRE_FALSE(bridge.is_stop());
}
