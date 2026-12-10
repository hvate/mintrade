/*
 * Unit tests for strategy position_monitor_t.
 */

#include "pricer/strategy/position_monitor_t.h"

#include <catch.hpp>

using namespace ploutus::pricer::strategy;

TEST_CASE("strategy position_monitor test", "[strat_position]")
{
    SECTION("fixed commission")
    {
        position_monitor_t pm("c", "fixed", 0.02, 2, 3);
        pm.on_price_updated(30);
        REQUIRE(pm.get_position().current_position == 0);
        REQUIRE(pm.get_position().theo_position == 0);
        pm.log("2");
        pm.on_order_placed(100, 25);
        REQUIRE(pm.get_position().theo_position == 100);
        REQUIRE(pm.get_position().theo_price == 25);
        pm.log("3");
        pm.on_price_updated(20);
        pm.log("4");
        pm.on_trade_done(20, 0, 18);
        REQUIRE(pm.get_position().current_position == 20);
        REQUIRE(pm.get_position().avg_filled_price == 18);
        REQUIRE(pm.get_position().avg_target_price == 25);
        REQUIRE(pm.get_position().total_volume == 20);
        REQUIRE((pm.get_position().total_commission > 0.3999999 &&
                 pm.get_position().total_commission < 0.4000001));
        REQUIRE((pm.get_position().total_theo_commission > 0.3999999 &&
                 pm.get_position().total_theo_commission < 0.4000001));
        pm.log("4.5");
        pm.on_price_updated(30);
        REQUIRE(pm.get_position().unrealized_pnl == 20*(30-18)*3);
        REQUIRE(pm.get_position().theo_u_pnl == 20*(30-25)*3);
        pm.log("5");
        pm.on_trade_done(20, 0, 20);
        REQUIRE(pm.get_position().current_position == 40);
        REQUIRE(pm.get_position().avg_filled_price == 19);
        REQUIRE(pm.get_position().avg_target_price == 25);
        REQUIRE(pm.get_position().total_volume == 40);
        REQUIRE((pm.get_position().total_commission > 0.7999999 &&
                 pm.get_position().total_commission < 0.8000001));
        REQUIRE((pm.get_position().total_theo_commission > 0.7999999 &&
                 pm.get_position().total_theo_commission < 0.8000001));
        pm.log("6");
        pm.on_price_updated(40);
        REQUIRE(pm.get_position().unrealized_pnl == 40*(40-19)*3);
        REQUIRE(pm.get_position().theo_u_pnl == 40*(40-25)*3);
        pm.log("7");
        pm.on_trade_done(0, 60, NAN);
        REQUIRE(pm.get_position().theo_position == 0);
        pm.log("8");
        pm.on_trade_done(-20, 0, 30);
        REQUIRE(pm.get_position().current_position == 20);
        REQUIRE(pm.get_position().avg_filled_price == 19);
        REQUIRE(pm.get_position().avg_target_price == 25);
        REQUIRE(pm.get_position().total_volume == 60);
        REQUIRE((pm.get_position().total_commission > 1.1999999 &&
                 pm.get_position().total_commission < 1.2000001));
        REQUIRE((pm.get_position().total_theo_commission > 1.1999999 &&
                 pm.get_position().total_theo_commission < 1.2000001));
        REQUIRE(pm.get_position().realized_pnl == (30-19)*20*3);
        REQUIRE(pm.get_position().theo_r_pnl == (30-25)*20*3);
        pm.log("9");
        pm.on_trade_done(-40, 0, 40);
        REQUIRE(pm.get_position().current_position == -20);
        REQUIRE(pm.get_position().avg_filled_price == 40);
        REQUIRE(pm.get_position().total_volume == 100);
        REQUIRE((pm.get_position().total_commission > 1.9999999 &&
                 pm.get_position().total_commission < 2.0000001));
        REQUIRE((pm.get_position().total_theo_commission > 1.9999999 &&
                 pm.get_position().total_theo_commission < 2.0000001));
        REQUIRE(pm.get_position().realized_pnl == (30-19)*20*3 + (40-19)*20*3);
        REQUIRE(pm.get_position().theo_r_pnl == (30-25)*20*3 + (40-25)*20*3);
        pm.log("10");
    }

    SECTION("unfixed commission")
    {

    }

    SECTION("safe adoption only when empty")
    {
        position_monitor_t pm("c", "fixed", 0.02, 2, 3);
        REQUIRE(pm.adopt_position(10, 20.0));
        REQUIRE(pm.get_position().current_position == 10);
        REQUIRE(pm.get_position().theo_position == 0);   // 在途量不变
        REQUIRE(pm.get_position().avg_filled_price == 20.0);
        REQUIRE_FALSE(pm.adopt_position(5, 21.0));
        REQUIRE(pm.get_position().current_position == 10);
    }
}
