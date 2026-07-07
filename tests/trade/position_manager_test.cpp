/*
 * 2026 Hvate
 * All rights reserved.
 *
 * position_manager_t — 持仓风控装饰器单测（限价、max_size、保证金、回报账本）。
 */

#include "config_fake.h"

#include <ploutus/trade/position_manager_t.h>
#include <ploutus/trade/order_handler_i.h>
#include <protobuf/order_t.pb.h>

#include <catch.hpp>

using namespace ploutus::trade;
using namespace ploutus::protobuf;
using namespace std;
using fake::config_t;

namespace
{
    static place_order_t make_open_order(
        const string& contract,
        int64_t volume,
        double price)
    {
        place_order_t order;
        order.set_contract(contract);
        order.set_volume(volume);
        order.set_price(price);
        order.set_time_condition(place_order_t::GFD);
        order.set_direction(place_order_t::OPEN);
        return order;
    }

    static bool try_place(
        position_manager_t& pm,
        place_order_t& order,
        order_result_t& result)
    {
        result.Clear();
        return pm.place_order(order, result);
    }

    class fail_once_tail_t final : public order_handler_i
    {
        public:
            fail_once_tail_t()
                : order_handler_i(nullptr)
                , fail_next_(true)
            {
            }

        private:
            bool pre_place_order(place_order_t&, order_result_t&) override
            {
                return true;
            }

            bool post_place_order(place_order_t&, order_result_t&, const bool success) override
            {
                if (fail_next_)
                {
                    fail_next_ = false;
                    return false;
                }

                return success;
            }

            void pre_on_result(order_result_t&) override
            {
            }

            void post_on_result(order_result_t&) override
            {
            }

            bool fail_next_;
    };

    static void load_tight_net_risk()
    {
        const auto risk = R"(
        {
            "total_margin": 123456,
            "default_max_net_size": 5,
            "default_max_size": 100,
            "max_size": { "rb": 100 },
            "max_net_size": { "rb": 5 },
            "margin": { "rb": 0.14 }
        }
        )";
        config_t::_load_conf("risk", risk);
    }

    static order_result_t make_open_fill(
        const string& contract,
        int volume,
        double price)
    {
        order_result_t result;
        result.set_contract(contract);
        result.set_direction(place_order_t::OPEN);
        result.set_volume(volume);
        result.set_price(price);
        result.set_filled_volume(volume);
        result.set_remain_volume(0);
        result.set_cancel_volume(0);
        result.set_status(order_result_t::FILLED);
        result.set_done(true);
        return result;
    }

} // namespace

TEST_CASE("position_manager loads per-contract max_size from risk conf", "[position_manager]")
{
    config_t::init_conf();
    auto pm = position_manager_t::new_position_manager(true);

    auto rb1705_reject = make_open_order("rb1705", 23, 3200.0);
    order_result_t rb1705_result;
    REQUIRE_FALSE(try_place(*pm, rb1705_reject, rb1705_result));
    REQUIRE(rb1705_result.status() == order_result_t::REJECT);
    REQUIRE(rb1705_result.reason() == order_result_t::EXCEED_MAX_POS);
    REQUIRE(rb1705_result.done());

    auto rb1710_reject = make_open_order("rb1710", 34, 3200.0);
    order_result_t rb1710_result;
    REQUIRE_FALSE(try_place(*pm, rb1710_reject, rb1710_result));
    REQUIRE(rb1710_result.reason() == order_result_t::EXCEED_MAX_POS);

    auto rb1710_accept = make_open_order("rb1710", 1, 3200.0);
    order_result_t accept_result;
    REQUIRE(try_place(*pm, rb1710_accept, accept_result));
    REQUIRE(rb1710_accept.direction() == place_order_t::OPEN);
}

TEST_CASE("position_manager rejects price outside runtime limits", "[position_manager]")
{
    config_t::init_conf();
    auto pm = position_manager_t::new_position_manager(true);
    pm->update_price_limits("rb1705", 3500.0, 3000.0);

    auto above = make_open_order("rb1705", 1, 3600.0);
    order_result_t above_result;
    REQUIRE_FALSE(try_place(*pm, above, above_result));
    REQUIRE(above_result.status() == order_result_t::REJECT);
    REQUIRE(above_result.reason() == order_result_t::EXCEED_PRICE_LIMIT);
    REQUIRE(above_result.done());

    auto below = make_open_order("rb1705", 1, 2900.0);
    order_result_t below_result;
    REQUIRE_FALSE(try_place(*pm, below, below_result));
    REQUIRE(below_result.reason() == order_result_t::EXCEED_PRICE_LIMIT);

    auto within = make_open_order("rb1705", 1, 3200.0);
    order_result_t within_result;
    REQUIRE(try_place(*pm, within, within_result));
}

TEST_CASE("position_manager rejects open when margin insufficient", "[position_manager]")
{
    config_t::init_conf();
    auto pm = position_manager_t::new_position_manager(true);
    pm->reset_margin(-120000);

    auto order = make_open_order("rb1705", 10, 3200.0);
    order_result_t result;
    REQUIRE_FALSE(try_place(*pm, order, result));
    REQUIRE(result.status() == order_result_t::REJECT);
    REQUIRE(result.reason() == order_result_t::EXCEED_MARGIN);
    REQUIRE(result.done());
}

TEST_CASE("position_manager update_price_limits clears invalid limits", "[position_manager]")
{
    config_t::init_conf();
    auto pm = position_manager_t::new_position_manager(true);
    pm->update_price_limits("rb1705", 3500.0, 3000.0);
    pm->update_price_limits("rb1705", 0.0, 0.0);

    auto order = make_open_order("rb1705", 1, 3200.0);
    order_result_t result;
    REQUIRE(try_place(*pm, order, result));
}

TEST_CASE("position_manager on_result fill updates max_size ledger", "[position_manager]")
{
    config_t::init_conf();
    auto pm = position_manager_t::new_position_manager(true);

    auto first = make_open_order("rb1705", 10, 3200.0);
    order_result_t first_result;
    REQUIRE(try_place(*pm, first, first_result));

    auto fill = make_open_fill("rb1705", 10, 3200.0);
    pm->on_result(fill);

    auto second = make_open_order("rb1705", 13, 3200.0);
    order_result_t second_result;
    REQUIRE_FALSE(try_place(*pm, second, second_result));
    REQUIRE(second_result.status() == order_result_t::REJECT);
    REQUIRE(second_result.reason() == order_result_t::EXCEED_MAX_POS);
}

TEST_CASE("position_manager undoes processing volume when inner place fails", "[position_manager]")
{
    config_t::init_conf();
    load_tight_net_risk();
    auto tail = make_shared<fail_once_tail_t>();
    auto pm = position_manager_t::new_position_manager(true, tail);

    auto first = make_open_order("rb1705", 4, 3200.0);
    order_result_t first_result;
    REQUIRE_FALSE(try_place(*pm, first, first_result));

    auto second = make_open_order("rb1705", 4, 3200.0);
    order_result_t second_result;
    REQUIRE(try_place(*pm, second, second_result));
}

TEST_CASE("position_manager reset_margin restores open capacity", "[position_manager]")
{
    config_t::init_conf();
    auto pm = position_manager_t::new_position_manager(true);
    pm->reset_margin(-120000);

    auto reject = make_open_order("rb1705", 10, 3200.0);
    order_result_t reject_result;
    REQUIRE_FALSE(try_place(*pm, reject, reject_result));
    REQUIRE(reject_result.reason() == order_result_t::EXCEED_MARGIN);

    pm->reset_margin(120000);

    auto accept = make_open_order("rb1705", 10, 3200.0);
    order_result_t accept_result;
    REQUIRE(try_place(*pm, accept, accept_result));
}
