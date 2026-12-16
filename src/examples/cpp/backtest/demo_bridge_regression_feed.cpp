/*
 * 2026 Hvate
 * All rights reserved.
 *
 * demo_bridge_regression_feed — bridge::regression_host_t 手工喂 tick / signal，读取 get_pnl。
 *
 * 对应 tests/backtest/bridge_regression_smoke_test.cpp 的可执行版入门。
 */

#include "demo_common.hpp"

#include <ploutus/backtest/bridge/regression_host_t.h>

#include <protobuf/market_data_t.pb.h>
#include <protobuf/signal_t.pb.h>

using namespace ploutus;
using namespace ploutus::examples;
using ploutus::bridge::regression_host_t;
using ploutus::protobuf::market_data_t;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::signal_t;

namespace
{
    uint64_t session_exchange_ns(int hour, int minute, int second = 0)
    {
        return static_cast<uint64_t>(hour * 3600 + minute * 60 + second) * 1000000000ULL;
    }

    void feed_pb_md(regression_host_t& bridge,
                    const std::string& contract,
                    double bid,
                    double ask,
                    uint64_t exchange_ns)
    {
        market_data_t md;
        md.set_contract(contract);
        md.mutable_timestamps()->set_exchange(exchange_ns);
        md.mutable_timestamps()->set_dataserver(exchange_ns + 1000000ULL);
        md.set_lastprice((bid + ask) * 0.5);
        md.set_volume(10);
        md.set_max_price(ask + 500.0);
        md.set_min_price(bid - 500.0);
        auto* b = md.add_bid();
        b->set_price(bid);
        b->set_volume(10);
        auto* a = md.add_ask();
        a->set_price(ask);
        a->set_volume(10);
        bridge.feed(msg_t::PUB_MKT, md.SerializeAsString());
    }

    void feed_pb_sig(regression_host_t& bridge,
                     const std::string& name,
                     double value,
                     uint64_t time)
    {
        signal_t sig;
        sig.set_name(name);
        sig.set_value(value);
        sig.set_time(time);
        sig.set_is_ready(true);
        bridge.feed(msg_t::PUB_SIG, sig.SerializeAsString());
    }

} // namespace

int main(int argc, char** argv)
{
    (void)argc;
    (void)argv;

    init_logging();
    print_banner("C++ demo: bridge regression feed");

    load_backtest_configs();

    const auto strat_name = strategy_name();
    std::cout << "strategy     : " << strat_name << "\n";
    std::cout << "feed pattern : PUB_SIG x2 -> PUB_MKT x2 (smoke)\n";

    regression_host_t bridge(strat_name);
    std::cout << "initial pnl  : " << bridge.get_pnl() << "\n";

    const uint64_t t_sig = session_exchange_ns(9, 30, 0);
    const uint64_t t_md = t_sig + 1000000000ULL;

    feed_pb_sig(bridge, "rb_bv_DIFF_LINEAR_SHIFT_1s", 100.0, t_sig);
    feed_pb_sig(bridge, "rb_tv_TYPE_5s", 100.0, t_sig);
    feed_pb_md(bridge, "rb1705", 3200.0, 3210.0, t_md);
    feed_pb_md(bridge, "rb1705", 3201.0, 3211.0, t_md + 1000000000ULL);

    const auto order_payload = bridge.take_serialized_order();
    std::cout << "--- result ---\n";
    std::cout << "stopped      : " << (bridge.is_stop() ? "yes" : "no") << "\n";
    std::cout << "pnl          : " << bridge.get_pnl() << "\n";
    std::cout << "spit bytes   : " << order_payload.size()
              << " (non-empty if Ts path emitted place_order)\n";

    return bridge.is_stop() ? 1 : 0;
}
