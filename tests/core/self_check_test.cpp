/*
 * Unit tests for ploutus::trade::self_trade_checker_t.
 */

#include <catch.hpp>
#include <ploutus/trade/self_trade_checker_t.h>

using namespace std;
using namespace ploutus::trade;
using namespace ploutus::protobuf;

TEST_CASE("self trade checker test", "[selfcheck]")
{
    auto pm = self_trade_checker_t::new_self_trade_checker();
    place_order_t order;
    order_result_t result;
    SECTION ("different contracts")
    {
        order.set_contract("aa");
        order.set_price(100);
        order.set_volume(100);
        order.set_time_condition(place_order_t::GFD);
        bool ret = pm->place_order(order, result);
        REQUIRE(ret == true);
        REQUIRE(result.done() == false);
        REQUIRE(result.reason() == order_result_t::NO_ERROR);

        order.set_contract("bb");
        order.set_time_condition(place_order_t::GFD);
        order.set_price(100);
        order.set_volume(-100);
        result.set_done(false);
        result.set_reason(order_result_t::NO_ERROR);
        ret = pm->place_order(order, result);
        REQUIRE(ret == true);
        REQUIRE(result.done() == false);
        REQUIRE(result.reason() == order_result_t::NO_ERROR);
    }

    SECTION ("buy then sell")
    {
        order.set_contract("aa");
        order.set_price(100);
        order.set_volume(100);
        order.set_time_condition(place_order_t::GFD);
        bool ret = pm->place_order(order, result);
        REQUIRE(ret == true);
        REQUIRE(result.done() == false);
        REQUIRE(result.reason() == order_result_t::NO_ERROR);

        order.set_price(101);
        order.set_time_condition(place_order_t::IOC);
        ret = pm->place_order(order, result);
        REQUIRE(ret == true);
        REQUIRE(result.done() == false);
        REQUIRE(result.reason() == order_result_t::NO_ERROR);

        result.set_done(true);
        result.set_contract("aa");
        result.set_time_condition(place_order_t::IOC);
        result.set_target_px(101);
        result.set_target_vo(100);
        pm->on_result(result);

        order.set_time_condition(place_order_t::GFD);
        order.set_price(100);
        order.set_volume(-100);
        result.set_done(false);
        result.set_reason(order_result_t::NO_ERROR);
        ret = pm->place_order(order, result);
        REQUIRE(ret == false);
        REQUIRE(result.done() == true);
        REQUIRE(result.reason() == order_result_t::SELF_TRADE);

        order.set_price(99);
        result.set_done(false);
        result.set_reason(order_result_t::NO_ERROR);
        ret = pm->place_order(order, result);
        REQUIRE(ret == false);
        REQUIRE(result.done() == true);
        REQUIRE(result.reason() == order_result_t::SELF_TRADE);

        order.set_price(101);
        result.set_done(false);
        result.set_reason(order_result_t::NO_ERROR);
        ret = pm->place_order(order, result);
        REQUIRE(ret == true);
        REQUIRE(result.done() == false);
        REQUIRE(result.reason() == order_result_t::NO_ERROR);

        order.set_time_condition(place_order_t::IOC);
        order.set_price(100);
        order.set_volume(-100);
        result.set_done(false);
        result.set_reason(order_result_t::NO_ERROR);
        ret = pm->place_order(order, result);
        REQUIRE(ret == false);
        REQUIRE(result.done() == true);
        REQUIRE(result.reason() == order_result_t::SELF_TRADE);

        order.set_price(99);
        result.set_done(false);
        result.set_reason(order_result_t::NO_ERROR);
        ret = pm->place_order(order, result);
        REQUIRE(ret == false);
        REQUIRE(result.done() == true);
        REQUIRE(result.reason() == order_result_t::SELF_TRADE);

        order.set_price(101);
        result.set_done(false);
        result.set_reason(order_result_t::NO_ERROR);
        ret = pm->place_order(order, result);
        REQUIRE(ret == true);
        REQUIRE(result.done() == false);
        REQUIRE(result.reason() == order_result_t::NO_ERROR);

        result.set_done(true);
        result.set_contract("aa");
        result.set_time_condition(place_order_t::GFD);
        result.set_target_px(100);
        result.set_target_vo(100);
        pm->on_result(result);
        order.set_price(100);
        order.set_volume(-100);
        result.set_done(false);
        result.set_reason(order_result_t::NO_ERROR);
        ret = pm->place_order(order, result);
        REQUIRE(ret == true);
        REQUIRE(result.done() == false);
        REQUIRE(result.reason() == order_result_t::NO_ERROR);
    }

    SECTION ("sell then buy")
    {
        order.set_contract("aa");
        order.set_price(100);
        order.set_volume(-100);
        order.set_time_condition(place_order_t::GFD);
        bool ret = pm->place_order(order, result);
        REQUIRE(ret == true);
        REQUIRE(result.done() == false);
        REQUIRE(result.reason() == order_result_t::NO_ERROR);

        order.set_price(99);
        order.set_time_condition(place_order_t::IOC);
        ret = pm->place_order(order, result);
        REQUIRE(ret == true);
        REQUIRE(result.done() == false);
        REQUIRE(result.reason() == order_result_t::NO_ERROR);

        result.set_done(true);
        result.set_contract("aa");
        result.set_time_condition(place_order_t::IOC);
        result.set_target_px(99);
        result.set_target_vo(-100);
        pm->on_result(result);

        order.set_time_condition(place_order_t::GFD);
        order.set_price(100);
        order.set_volume(100);
        result.set_done(false);
        result.set_reason(order_result_t::NO_ERROR);
        ret = pm->place_order(order, result);
        REQUIRE(ret == false);
        REQUIRE(result.done() == true);
        REQUIRE(result.reason() == order_result_t::SELF_TRADE);

        order.set_price(101);
        result.set_done(false);
        result.set_reason(order_result_t::NO_ERROR);
        ret = pm->place_order(order, result);
        REQUIRE(ret == false);
        REQUIRE(result.done() == true);
        REQUIRE(result.reason() == order_result_t::SELF_TRADE);

        order.set_price(99);
        result.set_done(false);
        result.set_reason(order_result_t::NO_ERROR);
        ret = pm->place_order(order, result);
        REQUIRE(ret == true);
        REQUIRE(result.done() == false);
        REQUIRE(result.reason() == order_result_t::NO_ERROR);

        order.set_time_condition(place_order_t::IOC);
        order.set_price(100);
        order.set_volume(100);
        result.set_done(false);
        result.set_reason(order_result_t::NO_ERROR);
        ret = pm->place_order(order, result);
        REQUIRE(ret == false);
        REQUIRE(result.done() == true);
        REQUIRE(result.reason() == order_result_t::SELF_TRADE);

        order.set_price(101);
        result.set_done(false);
        result.set_reason(order_result_t::NO_ERROR);
        ret = pm->place_order(order, result);
        REQUIRE(ret == false);
        REQUIRE(result.done() == true);
        REQUIRE(result.reason() == order_result_t::SELF_TRADE);

        order.set_price(99);
        result.set_done(false);
        result.set_reason(order_result_t::NO_ERROR);
        ret = pm->place_order(order, result);
        REQUIRE(ret == true);
        REQUIRE(result.done() == false);
        REQUIRE(result.reason() == order_result_t::NO_ERROR);

        result.set_done(true);
        result.set_contract("aa");
        result.set_time_condition(place_order_t::GFD);
        result.set_target_px(100);
        result.set_target_vo(-100);
        pm->on_result(result);
        order.set_price(100);
        order.set_volume(100);
        result.set_done(false);
        result.set_reason(order_result_t::NO_ERROR);
        ret = pm->place_order(order, result);
        REQUIRE(ret == true);
        REQUIRE(result.done() == false);
        REQUIRE(result.reason() == order_result_t::NO_ERROR);
    }

    SECTION ("consecutive IOC at crossing price")
    {
        order.set_contract("aa");
        order.set_price(100);
        order.set_volume(100);
        order.set_time_condition(place_order_t::IOC);
        bool ret = pm->place_order(order, result);
        REQUIRE(ret == true);
        REQUIRE(result.done() == false);
        REQUIRE(result.reason() == order_result_t::NO_ERROR);

        order.set_volume(-100);
        result.set_done(false);
        result.set_reason(order_result_t::NO_ERROR);
        ret = pm->place_order(order, result);
        REQUIRE(ret == false);
        REQUIRE(result.done() == true);
        REQUIRE(result.reason() == order_result_t::SELF_TRADE);

        result.set_done(true);
        result.set_contract("aa");
        result.set_time_condition(place_order_t::IOC);
        result.set_target_px(100);
        result.set_target_vo(100);
        pm->on_result(result);

        order.set_volume(-100);
        result.set_done(false);
        result.set_reason(order_result_t::NO_ERROR);
        ret = pm->place_order(order, result);
        REQUIRE(ret == true);
        REQUIRE(result.done() == false);
        REQUIRE(result.reason() == order_result_t::NO_ERROR);
    }
}
