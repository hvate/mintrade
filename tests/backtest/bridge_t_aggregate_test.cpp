/*
 * 2026 Hvate
 * All rights reserved.
 *
 * bridge_t — 多策略 PnL/lastupdate 聚合与 td_sim 统计委托单测。
 */
#include "config_fake.h"
#include "regression_fixture.h"
#include "ploutus/backtest/bridge/bridge_t.h"

#include <ploutus/backtest/exchange/td_market_t.h>
#include <ploutus/pricer/strategy/regression_t.h>
#include <ploutus/protobuf/msg_t.h>

#include <catch.hpp>
#include <memory>

using namespace ploutus::bridge;
using namespace ploutus::exchange;
using namespace ploutus::pricer::strategy;
using namespace regression_test;
using fake::config_t;

namespace
{
    class test_bridge_t final : public bridge_t
    {
        public:
            explicit test_bridge_t(std::shared_ptr<td_sim_i> td)
              : bridge_t(td)
            {
            }

            void add_strategy(const std::string&) override
            {
            }

            uint64_t run() override
            {
                return 0;
            }

            void add_strat_for_test(std::shared_ptr<regression_t> strat)
            {
                strats_.push_back(strat);
            }
    };

} // namespace

TEST_CASE("bridge_t empty strategies aggregate zero pnl and lastupdate", "[bridge][aggregate]")
{
    config_t::init_conf();
    auto ss = std::make_shared<regression_ss_fake_t>();
    auto td = std::make_shared<td_market_t>(ss, 0.0);
    test_bridge_t bridge(td);

    REQUIRE(bridge.get_total_pnl() == Approx(0.0));
    REQUIRE(bridge.get_lastupdate() == 0);
    REQUIRE(bridge.get_rejected_order() == 0);
    REQUIRE(bridge.get_filled_order() == 0);
    REQUIRE(bridge.get_cancel_qty() == 0);
    REQUIRE(bridge.get_filled_qty() == 0);
}

TEST_CASE("bridge_t get_total_pnl sums registered strategies", "[bridge][aggregate]")
{
    config_t::init_conf();
    auto ss = std::make_shared<regression_ss_fake_t>();
    auto td = std::make_shared<td_market_t>(ss, 0.0);
    test_bridge_t bridge(td);

    auto strat = regression_t::new_strategy("regression.smoke", "20161111", td, ss);
    strat->start();
    bridge.add_strat_for_test(strat);

    REQUIRE(bridge.get_total_pnl() == Approx(strat->get_pnl()));
}

TEST_CASE("bridge_t get_lastupdate is max across strategies", "[bridge][aggregate]")
{
    config_t::init_conf();
    auto ss = std::make_shared<regression_ss_fake_t>();
    auto td = std::make_shared<td_market_t>(ss, 0.0);
    test_bridge_t bridge(td);

    const uint64_t t0 = session_exchange_ns(9, 30, 0);
    const uint64_t t1 = session_exchange_ns(10, 15, 0);

    auto strat_a = regression_t::new_strategy("regression.smoke", "20161111", td, ss);
    auto strat_b = regression_t::new_strategy("regression.smoke", "20161111", td, ss);
    strat_a->start();
    strat_b->start();

    ss->update_md("rb", 3200.0, 3210.0, t0);
    strat_a->recv(ploutus::protobuf::msg_t{ploutus::protobuf::msg_t::PUB_MKT, nullptr});

    ss->update_md("rb", 3205.0, 3215.0, t1);
    strat_b->recv(ploutus::protobuf::msg_t{ploutus::protobuf::msg_t::PUB_MKT, nullptr});

    bridge.add_strat_for_test(strat_a);
    bridge.add_strat_for_test(strat_b);

    REQUIRE(bridge.get_lastupdate() == t1);
}
