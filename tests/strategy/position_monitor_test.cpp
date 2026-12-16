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
        pm.on_trade_done(20, 0, 18, 25);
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
        pm.on_trade_done(20, 0, 20, 25);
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
        pm.on_trade_done(0, 60, NAN, 25);
        REQUIRE(pm.get_position().theo_position == 0);
        pm.log("8");
        pm.on_trade_done(-20, 0, 30, NAN);   // 没有委托价：理论价按成交价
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
        pm.on_trade_done(-40, 0, 40, NAN);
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

// [commission] 日志用：每笔成交返回本笔手续费、累计值和算式，人可以按日志里的算式逐笔复算
TEST_CASE("position_monitor reports the commission of each fill", "[strat_position]")
{
    SECTION("by traded value")
    {
        position_monitor_t pm("rb1705", "percentage", 0.0002, 1, 10);
        pm.on_order_placed(4, 3031);
        const auto first = pm.on_trade_done(2, 0, 3032, 3031);   // 理论手续费按委托价 3031 算
        REQUIRE(first.commission == Approx(0.0002 * 2 * 3032 * 10));
        REQUIRE(first.theo_commission == Approx(0.0002 * 2 * 3031 * 10));
        REQUIRE(first.total_commission == Approx(first.commission));
        REQUIRE(pm.commission_formula(2, 3032) == "0.0002*2*3032*10");

        const auto second = pm.on_trade_done(2, 0, 3040, 3031);   // 整单成交完，理论价仍是委托价
        REQUIRE(second.commission == Approx(0.0002 * 2 * 3040 * 10));
        REQUIRE(second.theo_commission == Approx(0.0002 * 2 * 3031 * 10));
        REQUIRE(second.total_commission == Approx(first.commission + second.commission));
        REQUIRE(second.total_commission == Approx(pm.get_position().total_commission));
        REQUIRE(pm.commission_formula(-2, 3040) == "0.0002*2*3040*10");
    }

    SECTION("fixed per lot")
    {
        position_monitor_t pm("c", "fixed", 1.5, 1, 10);
        pm.on_order_placed(-3, 100);
        const auto fill = pm.on_trade_done(-3, 0, 100, 100);
        REQUIRE(fill.commission == Approx(4.5));
        REQUIRE(pm.commission_formula(-3, 100) == "1.5*3");
    }

    SECTION("a pure cancel charges nothing and keeps the totals")
    {
        position_monitor_t pm("c", "fixed", 1.5, 1, 10);
        pm.on_order_placed(4, 100);
        pm.on_trade_done(1, 0, 100, 100);
        const auto cancel = pm.on_trade_done(0, 3, NAN, 100);
        REQUIRE(cancel.commission == 0.0);
        REQUIRE(cancel.total_commission == Approx(1.5));
    }
}

// 理论价（滑点、理论手续费、理论盈亏的基准）取这笔成交所属委托的价格
TEST_CASE("position_monitor measures each fill against its own order price", "[strat_position]")
{
    SECTION("an order filled in one report keeps its order price")
    {
        // 整单在一条回报里成交完：理论价仍是委托价，滑点是成交价与委托价之差
        position_monitor_t pm("rb1705", "percentage", 0.0001, 1, 10);
        pm.on_order_placed(2, 100);
        const auto fill = pm.on_trade_done(2, 0, 101, 100);
        REQUIRE(pm.get_position().theo_position == 0);
        REQUIRE(pm.get_position().avg_filled_price == 101);
        REQUIRE(pm.get_position().avg_target_price == 100);
        REQUIRE(fill.theo_commission == Approx(0.0001 * 2 * 100 * 10));

        pm.on_price_updated(105);
        REQUIRE(pm.get_position().unrealized_pnl == Approx(2 * (105 - 101) * 10));
        REQUIRE(pm.get_position().theo_u_pnl == Approx(2 * (105 - 100) * 10));
        // 每手成交比委托价差 1 个 tick
        REQUIRE(pm.get_position().avg_slippage == Approx(1.0));
    }

    SECTION("two orders in flight are each measured against their own price")
    {
        // theo_price 只记最近一笔下单价（99）；先成交的是 100 的那张
        position_monitor_t pm("rb1705", "fixed", 0.0, 1, 10);
        pm.on_order_placed(1, 100);
        pm.on_order_placed(1, 99);
        REQUIRE(pm.get_position().theo_price == 99);
        pm.on_trade_done(1, 0, 100, 100);
        REQUIRE(pm.get_position().avg_target_price == 100);
        pm.on_trade_done(1, 0, 99, 99);
        REQUIRE(pm.get_position().avg_target_price == Approx(99.5));
        REQUIRE(pm.get_position().avg_slippage == Approx(0.0));
    }

    SECTION("a fill without an order price is measured against the fill price")
    {
        position_monitor_t pm("rb1705", "fixed", 0.0, 1, 10);
        pm.on_order_placed(1, 0.0);   // 市价单
        pm.on_trade_done(1, 0, 102, 0.0);
        REQUIRE(pm.get_position().avg_target_price == 102);
        pm.on_trade_done(-1, 0, 103, NAN);
        REQUIRE(pm.get_position().theo_r_pnl == Approx(pm.get_position().realized_pnl));
    }
}
