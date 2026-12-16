/*
 * Extended smoke tests for bridge::regression_host_t.
 */

#include "config_fake.h"
#include "regression_fixture.h"
#include "ploutus/backtest/bridge/regression_host_t.h"

#include <protobuf/order_t.pb.h>
#include <protobuf/signal_t.pb.h>
#include <protobuf/market_data_t.pb.h>

#include <catch.hpp>

using fake::config_t;
using namespace ploutus::bridge;
using namespace ploutus::protobuf;
using namespace regression_test;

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

} // namespace

TEST_CASE("bridge regression_host_t smoke construct", "[bridge][regression][smoke]")
{
    config_t::init_conf();
    regression_host_t bridge("regression.smoke");
    REQUIRE(bridge.get_pnl() == Approx(0.0));
    REQUIRE_FALSE(bridge.is_stop());
    REQUIRE(bridge.spit().empty());
}

TEST_CASE("bridge regression_host_t feed tick and signal without crash", "[bridge][regression][smoke]")
{
    config_t::init_conf();
    regression_host_t bridge("regression.smoke");
    const uint64_t t_sig = session_exchange_ns(9, 30, 0);
    const uint64_t t_md = t_sig + 1000000000ULL;

    feed_pb_sig(bridge, "rb_bv_DIFF_LINEAR_SHIFT_1s", 100.0, t_sig);
    feed_pb_sig(bridge, "rb_tv_TYPE_5s", 100.0, t_sig);
    feed_pb_md(bridge, "rb1705", 3200.0, 3210.0, t_md);
    feed_pb_md(bridge, "rb1705", 3200.0, 3210.0, t_md + 500000000ULL);

    REQUIRE_FALSE(bridge.is_stop());
}

TEST_CASE("bridge regression_host_t ord sts feed", "[bridge][regression][smoke]")
{
    config_t::init_conf();
    regression_host_t bridge("regression.smoke");

    order_result_t result;
    fill_pb_order_result(result, "rb1705", 1, order_result_t::FILLED, true, 1, 3200.0);
    bridge.feed(msg_t::ORD_STS, result.SerializeAsString());

    REQUIRE_FALSE(bridge.is_stop());
}

TEST_CASE("bridge regression_host_t strong signal may emit place order", "[bridge][regression]")
{
    config_t::init_conf();
    regression_host_t bridge("regression.smoke");
    const uint64_t t_sig = session_exchange_ns(9, 30, 0);
    const uint64_t t_md = t_sig + 1000000000ULL;

    feed_pb_sig(bridge, "rb_bv_DIFF_LINEAR_SHIFT_1s", 100.0, t_sig);
    feed_pb_sig(bridge, "rb_tv_TYPE_5s", 100.0, t_sig);
    feed_pb_md(bridge, "rb1705", 3200.0, 3210.0, t_md);

    const std::string payload = bridge.spit();
    REQUIRE_FALSE(payload.empty());

    place_order_t place;
    REQUIRE(place.ParseFromString(payload));
    REQUIRE(place.contract() == "rb1705");
    REQUIRE(place.volume() > 0);
    REQUIRE(place.price() == Approx(3200.0));
    REQUIRE_FALSE(bridge.is_stop());
}
