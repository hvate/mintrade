/*
 * Unit tests for trade order_handler decorator chain rollback (P0-2).
 */

#include "config_fake.h"

#include <ploutus/trade/order_manager_t.h>
#include <ploutus/trade/position_manager_t.h>
#include <ploutus/trade/self_trade_checker_t.h>
#include <ploutus/interface/receptor_i.h>
#include <ploutus/trade/strategy_manager_t.h>
#include <protobuf/order_t.pb.h>

#include <catch.hpp>

using namespace ploutus::trade;
using namespace ploutus::protobuf;
using namespace ploutus::i;
using namespace std;
using fake::config_t;

namespace
{
    struct handler_chain_fixture_t
    {
            handler_chain_fixture_t()
            {
                pm = position_manager_t::new_position_manager(true);
                om = order_manager_t::new_order_manager(pm);
                sc = self_trade_checker_t::new_self_trade_checker(om);
                sm = strategy_manager_t::new_strategy_manager(sc);
            }

            shared_ptr<position_manager_t> pm;
            shared_ptr<order_manager_t> om;
            shared_ptr<self_trade_checker_t> sc;
            shared_ptr<strategy_manager_t> sm;
    };

    static place_order_t make_gfd_order(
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

    static place_order_t make_ioc_order(
        const string& contract,
        int64_t volume,
        double price)
    {
        place_order_t order;
        order.set_contract(contract);
        order.set_volume(volume);
        order.set_price(price);
        order.set_time_condition(place_order_t::IOC);
        order.set_direction(place_order_t::OPEN);
        return order;
    }

    static bool try_place(
        strategy_manager_t& sm,
        place_order_t& order,
        const uint64_t local_id,
        order_result_t& result)
    {
        result.Clear();
        result.set_local_id(local_id);
        return sm.place_order(order, result);
    }

    class ord_sts_collector_t final : public receptor_i
    {
        public:
            void recv(const msg_t& msg) override
            {
                if (msg.type == msg_t::ORD_STS)
                {
                    results_.push_back(*static_cast<const order_result_t*>(msg.buf));
                }
            }

            const vector<order_result_t>& results() const { return results_; }

        private:
            vector<order_result_t> results_;
    };

} // namespace

TEST_CASE("order handler chain erases id2state on max_size reject", "[trade][order_handler_chain]")
{
    config_t::init_conf();
    handler_chain_fixture_t chain;

    auto order = make_gfd_order("rb1705", 100, 3200.0);
    order_result_t result;
    const uint64_t local_id = 10001;

    REQUIRE_FALSE(try_place(*chain.sm, order, local_id, result));
    REQUIRE(result.done());
    REQUIRE(result.status() == order_result_t::REJECT);
    REQUIRE(result.reason() == order_result_t::EXCEED_MAX_POS);
    REQUIRE(chain.om->tracked_order_count() == 0);
    REQUIRE_FALSE(chain.om->has_tracked_order(local_id));
}

TEST_CASE("order handler chain id2state does not grow on repeated rejects", "[trade][order_handler_chain]")
{
    config_t::init_conf();
    handler_chain_fixture_t chain;

    for (uint64_t id = 20001; id < 20006; ++id)
    {
        auto order = make_gfd_order("rb1705", 100, 3200.0);
        order_result_t result;
        REQUIRE_FALSE(try_place(*chain.sm, order, id, result));
        REQUIRE(result.status() == order_result_t::REJECT);
        REQUIRE(result.reason() == order_result_t::EXCEED_MAX_POS);
    }

    REQUIRE(chain.om->tracked_order_count() == 0);
}

TEST_CASE("order handler chain rejects price above max limit", "[trade][order_handler_chain]")
{
    config_t::init_conf();
    handler_chain_fixture_t chain;
    chain.pm->update_price_limits("rb1705", 3500.0, 3000.0);

    auto order = make_gfd_order("rb1705", 1, 3600.0);
    order_result_t result;
    const uint64_t local_id = 21001;

    REQUIRE_FALSE(try_place(*chain.sm, order, local_id, result));
    REQUIRE(result.done());
    REQUIRE(result.status() == order_result_t::REJECT);
    REQUIRE(result.reason() == order_result_t::EXCEED_PRICE_LIMIT);
    REQUIRE(chain.om->tracked_order_count() == 0);
    REQUIRE_FALSE(chain.om->has_tracked_order(local_id));
}

TEST_CASE("order handler chain rejects price below min limit", "[trade][order_handler_chain]")
{
    config_t::init_conf();
    handler_chain_fixture_t chain;
    chain.pm->update_price_limits("rb1705", 3500.0, 3000.0);

    auto order = make_gfd_order("rb1705", 1, 2900.0);
    order_result_t result;
    const uint64_t local_id = 21002;

    REQUIRE_FALSE(try_place(*chain.sm, order, local_id, result));
    REQUIRE(result.done());
    REQUIRE(result.status() == order_result_t::REJECT);
    REQUIRE(result.reason() == order_result_t::EXCEED_PRICE_LIMIT);
    REQUIRE(chain.om->tracked_order_count() == 0);
}

TEST_CASE("order handler chain accepts price within limits", "[trade][order_handler_chain]")
{
    config_t::init_conf();
    handler_chain_fixture_t chain;
    chain.pm->update_price_limits("rb1705", 3500.0, 3000.0);

    auto order = make_gfd_order("rb1705", 1, 3200.0);
    order_result_t result;
    const uint64_t local_id = 21003;

    REQUIRE(try_place(*chain.sm, order, local_id, result));
    REQUIRE(chain.om->tracked_order_count() == 1);
    REQUIRE(chain.om->has_tracked_order(local_id));
}

TEST_CASE("order handler chain skips price limit when limits not configured", "[trade][order_handler_chain]")
{
    config_t::init_conf();
    handler_chain_fixture_t chain;

    auto order = make_gfd_order("rb1710", 1, 3200.0);
    order_result_t result;
    const uint64_t local_id = 21004;

    REQUIRE(try_place(*chain.sm, order, local_id, result));
    REQUIRE(chain.om->tracked_order_count() == 1);
}

TEST_CASE("order handler chain skips price limit for zero price", "[trade][order_handler_chain]")
{
    config_t::init_conf();
    handler_chain_fixture_t chain;
    chain.pm->update_price_limits("rb1705", 3500.0, 3000.0);

    auto order = make_gfd_order("rb1705", 1, 0.0);
    order_result_t result;
    const uint64_t local_id = 21005;

    REQUIRE(try_place(*chain.sm, order, local_id, result));
    REQUIRE(chain.om->tracked_order_count() == 1);
}

TEST_CASE("order handler chain uses runtime update_price_limits", "[trade][order_handler_chain]")
{
    config_t::init_conf();
    handler_chain_fixture_t chain;
    chain.pm->update_price_limits("rb1710", 3400.0, 3100.0);

    auto reject = make_gfd_order("rb1710", 1, 3500.0);
    order_result_t reject_result;
    REQUIRE_FALSE(try_place(*chain.sm, reject, 21006, reject_result));
    REQUIRE(reject_result.reason() == order_result_t::EXCEED_PRICE_LIMIT);

    auto accept = make_gfd_order("rb1710", 1, 3200.0);
    order_result_t accept_result;
    REQUIRE(try_place(*chain.sm, accept, 21007, accept_result));
    REQUIRE(chain.om->has_tracked_order(21007));
}

TEST_CASE("order handler chain GFD self-trade reject then retry succeeds", "[trade][order_handler_chain]")
{
    config_t::init_conf();
    handler_chain_fixture_t chain;

    auto buy = make_gfd_order("rb1705", 10, 100.0);
    order_result_t buy_result;
    REQUIRE(try_place(*chain.sm, buy, 30001, buy_result));

    auto cross_sell = make_gfd_order("rb1705", -5, 100.0);
    order_result_t reject_result;
    REQUIRE_FALSE(try_place(*chain.sm, cross_sell, 30002, reject_result));
    REQUIRE(reject_result.status() == order_result_t::REJECT);
    REQUIRE(reject_result.reason() == order_result_t::SELF_TRADE);
    REQUIRE(chain.om->tracked_order_count() == 1);
    REQUIRE_FALSE(chain.om->has_tracked_order(30002));

    auto safe_sell = make_gfd_order("rb1705", -5, 101.0);
    order_result_t retry_result;
    REQUIRE(try_place(*chain.sm, safe_sell, 30003, retry_result));
    REQUIRE(chain.om->tracked_order_count() == 2);
    REQUIRE(chain.om->has_tracked_order(30001));
    REQUIRE(chain.om->has_tracked_order(30003));
}

TEST_CASE("strategy_manager forwards IOC PARTIAL to receptor", "[trade][strategy_manager]")
{
    config_t::init_conf();
    handler_chain_fixture_t chain;
    ord_sts_collector_t collector;
    const uint64_t local_id = 60001;
    chain.sm->add(local_id, shared_ptr<receptor_i>(&collector, [](receptor_i*) {}));

    order_result_t partial;
    partial.set_local_id(local_id);
    partial.set_contract("rb1705");
    partial.set_time_condition(place_order_t::IOC);
    partial.set_status(order_result_t::PARTIAL);
    partial.set_done(false);
    partial.set_filled_volume(3);
    partial.set_remain_volume(7);
    chain.sm->on_result(partial);

    REQUIRE(collector.results().size() == 1);
    REQUIRE(collector.results()[0].status() == order_result_t::PARTIAL);
    REQUIRE(collector.results()[0].filled_volume() == 3);
    REQUIRE_FALSE(collector.results()[0].done());
    REQUIRE(chain.sm->has_receptor_for_test(local_id));
}

TEST_CASE("strategy_manager forwards IOC done and clears receptor", "[trade][strategy_manager]")
{
    config_t::init_conf();
    handler_chain_fixture_t chain;
    ord_sts_collector_t collector;
    const uint64_t local_id = 60002;
    chain.sm->add(local_id, shared_ptr<receptor_i>(&collector, [](receptor_i*) {}));

    order_result_t done_result;
    done_result.set_local_id(local_id);
    done_result.set_contract("rb1705");
    done_result.set_time_condition(place_order_t::IOC);
    done_result.set_status(order_result_t::FILLED);
    done_result.set_done(true);
    chain.sm->on_result(done_result);

    REQUIRE(collector.results().size() == 1);
    REQUIRE(collector.results()[0].status() == order_result_t::FILLED);
    REQUIRE(collector.results()[0].done());
    REQUIRE_FALSE(chain.sm->has_receptor_for_test(local_id));
}

TEST_CASE("order handler chain IOC self-trade reject then retry after done", "[trade][order_handler_chain]")
{
    config_t::init_conf();
    handler_chain_fixture_t chain;

    auto buy = make_ioc_order("rb1705", 10, 100.0);
    order_result_t buy_result;
    REQUIRE(try_place(*chain.sm, buy, 40001, buy_result));

    auto cross_sell = make_ioc_order("rb1705", -10, 100.0);
    order_result_t reject_result;
    REQUIRE_FALSE(try_place(*chain.sm, cross_sell, 40002, reject_result));
    REQUIRE(reject_result.status() == order_result_t::REJECT);
    REQUIRE(reject_result.reason() == order_result_t::SELF_TRADE);
    REQUIRE(chain.om->tracked_order_count() == 1);
    REQUIRE_FALSE(chain.om->has_tracked_order(40002));

    order_result_t done_result;
    done_result.set_local_id(40001);
    done_result.set_contract("rb1705");
    done_result.set_time_condition(place_order_t::IOC);
    done_result.set_target_px(100.0);
    done_result.set_target_vo(10);
    done_result.set_done(true);
    chain.sm->on_result(done_result);

    auto retry_sell = make_ioc_order("rb1705", -10, 100.0);
    order_result_t retry_result;
    REQUIRE(try_place(*chain.sm, retry_sell, 40003, retry_result));
    REQUIRE(chain.om->tracked_order_count() == 2);
    REQUIRE(chain.om->has_tracked_order(40001));
    REQUIRE(chain.om->has_tracked_order(40003));
}

TEST_CASE("order_manager skips avg update when filled_volume is zero", "[trade][order_manager]")
{
    config_t::init_conf();
    auto om = order_manager_t::new_order_manager(nullptr);

    auto order = make_gfd_order("rb1705", 10, 100.0);
    order_result_t place_result;
    place_result.set_local_id(50001);
    REQUIRE(om->place_order(order, place_result));
    REQUIRE(om->has_tracked_order(50001));

    order_result_t partial;
    partial.set_local_id(50001);
    partial.set_filled_volume(5);
    partial.set_remain_volume(5);
    partial.set_cancel_volume(0);
    partial.set_price(100.0);
    partial.set_volume(5);
    partial.set_done(false);
    om->on_result(partial);

    order_result_t zero_filled;
    zero_filled.set_local_id(50001);
    zero_filled.set_filled_volume(0);
    zero_filled.set_remain_volume(10);
    zero_filled.set_cancel_volume(0);
    zero_filled.set_price(101.0);
    zero_filled.set_volume(3);
    zero_filled.set_done(false);
    REQUIRE_NOTHROW(om->on_result(zero_filled));
    REQUIRE(om->has_tracked_order(50001));
}
