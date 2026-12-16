/*
 * 2026 Hvate
 * All rights reserved.
 *
 * bridge::regressionv3_t — 外接 Ss + td_sim 构造与统计委托 smoke 单测。
 */
#include "config_fake.h"
#include "regression_fixture.h"
#include "ploutus/backtest/bridge/regression_v3_t.h"

#include <ploutus/backtest/exchange/td_market_t.h>

#include <memory>
#include <catch.hpp>

using fake::config_t;
using namespace regression_test;
using namespace ploutus::bridge;
using namespace ploutus::exchange;

namespace 
{
    class td_market_inject_t final : public td_market_t
    {
        public:
            using td_market_t::td_market_t;

        void inject_rejected(const std::string& contract, const int count)
        {
            rejected_order_[contract] = count;
        }

    };
}


TEST_CASE("bridge regressionv3_t smoke construct", "[bridge][regressionv3][smoke]")
{
    config_t::init_conf();
    auto ss = std::make_shared<regression_ss_fake_t>();
    auto td = std::make_shared<td_market_t>(ss, 0.0);

    regressionv3_t host("regression.smoke", "20161111", td, ss);

    REQUIRE(host.get_total_pnl() == Approx(0.0));
    REQUIRE(host.get_lastupdate() == 0);
    REQUIRE(host.get_rejected_order() == 0);
    REQUIRE(host.get_filled_order() == 0);
    REQUIRE(host.get_cancel_qty() == 0);
    REQUIRE(host.get_filled_qty() == 0);
    REQUIRE(host.get_slippage() == Approx(0.0));
}

TEST_CASE("bridge regressionv3_t stats delegate to td_sim", "[bridge][regressionv3][smoke]")
{
    config_t::init_conf();
    auto ss = std::make_shared<regression_ss_fake_t>();
    auto td = std::make_shared<td_market_inject_t>(ss, 0.0);
    td->inject_rejected("rb1705", 3);

    regressionv3_t host("regression.smoke", "20161111", td, ss);

    REQUIRE(host.get_rejected_order() == 3);
}
