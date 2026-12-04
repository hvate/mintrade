/*
 * Unit tests for strategy order_handler_t.
 */

#include "md/md_fake.h"
#include "pricer/strategy/order_handler_t.h"
#include "td_fake.h"

#include <ploutus/protobuf/msg_t.h>
#include "types/market_data_t.h"
#include <protobuf/order_t.pb.h>

#include <catch.hpp>
#include <memory>

using namespace ploutus::pricer::strategy;
using namespace ploutus::i;
using namespace ploutus::signal;
using namespace ploutus::protobuf;
using namespace std;
using fake_td_t = strategy::fake::td_exchange_t;
using fake_md_t = fake::md_exchange_t;

TEST_CASE("order_handler_t test", "[order_handler]")
{
    SECTION("order handler")
    {
        auto td = make_shared<fake_td_t>();
        auto fake_md = make_shared<fake_md_t>();
        shared_ptr<position_monitor_t> pm(new position_monitor_t("c", "fixed", 0.02, 2, 3));
        auto poh = make_shared<order_handler_t>(
                "c",
                "c log",
                2,
                pm,
                td,
                fake_md);
        order_handler_t& oh = *poh;
        ploutus::types::market_data_t md;
        msg_t msg{msg_t::ACK_MKT, &md};
        oh.recv(msg);
        md.bid[0].volume = md.ask[0].volume = 1;
        md.bid[0].price = md.ask[0].price = 30;
        msg.type = msg_t::PUB_MKT;
        oh.recv(msg);
        REQUIRE(oh.get_position().current_position == 0);
        REQUIRE(oh.get_position().theo_position == 0);

        oh.gfd_limit_order(12345, 100, 25);
        REQUIRE(oh.has_ask() == false);
        REQUIRE(oh.has_bid() == true);
        REQUIRE(oh.has_bid(17) == true);
        REQUIRE(oh.has_bid(25) == true);
        REQUIRE(oh.has_bid(30) == false);
        REQUIRE(oh.has_order() == true);
        REQUIRE(oh.get_last_order_time() == 12345);
        REQUIRE(oh.get_order_number() == 0);
        REQUIRE(oh.get_cancel_count() == 0);
        REQUIRE(oh.get_position().theo_position == 100);
        REQUIRE(oh.get_position().theo_price == 25);

        md.bid[0].price = md.ask[0].price = 20;
        oh.recv(msg);

        td->on_order(0, order_result_t::PARTIAL, 20, 0, 18, false);
        REQUIRE(oh.get_position().current_position == 20);
        REQUIRE(oh.get_position().avg_filled_price == 18);
        REQUIRE(oh.get_position().avg_target_price == 25);
        REQUIRE(oh.get_position().total_volume == 20);
        REQUIRE((oh.get_position().total_commission > 0.3999999 &&
                 oh.get_position().total_commission < 0.4000001));
        REQUIRE((oh.get_position().total_theo_commission > 0.3999999 &&
                 oh.get_position().total_theo_commission < 0.4000001));
        md.bid[0].price = md.ask[0].price = 30;
        oh.recv(msg);
        REQUIRE(oh.get_position().unrealized_pnl == 20*(30-18)*3);
        REQUIRE(oh.get_position().theo_u_pnl == 20*(30-25)*3);
        td->on_order(0, order_result_t::PARTIAL, 20, 0, 20, false);
        REQUIRE(oh.get_position().current_position == 40);
        REQUIRE(oh.get_position().avg_filled_price == 19);
        REQUIRE(oh.get_position().avg_target_price == 25);
        REQUIRE(oh.get_position().total_volume == 40);
        REQUIRE((oh.get_position().total_commission > 0.7999999 &&
                 oh.get_position().total_commission < 0.8000001));
        REQUIRE((oh.get_position().total_theo_commission > 0.7999999 &&
                 oh.get_position().total_theo_commission < 0.8000001));
        md.bid[0].price = md.ask[0].price = 40;
        oh.recv(msg);
        REQUIRE(oh.get_position().unrealized_pnl == 40*(40-19)*3);
        REQUIRE(oh.get_position().theo_u_pnl == 40*(40-25)*3);

        td->on_order(0, order_result_t::PARTIAL, 0, 60, NAN, false);
        REQUIRE(oh.get_position().theo_position == 0);

        td->on_order(0, order_result_t::PARTIAL, -20, 0, 30, false);
        REQUIRE(oh.get_position().current_position == 20);
        REQUIRE(oh.get_position().avg_filled_price == 19);
        REQUIRE(oh.get_position().avg_target_price == 25);
        REQUIRE(oh.get_position().total_volume == 60);
        REQUIRE((oh.get_position().total_commission > 1.1999999 &&
                 oh.get_position().total_commission < 1.2000001));
        REQUIRE((oh.get_position().total_theo_commission > 1.1999999 &&
                 oh.get_position().total_theo_commission < 1.2000001));
        REQUIRE(oh.get_position().realized_pnl == (30-19)*20*3);
        REQUIRE(oh.get_position().theo_r_pnl == (30-25)*20*3);

        td->on_order(0, order_result_t::PARTIAL, -40, 0, 40, false);
        REQUIRE(oh.get_position().current_position == -20);
        REQUIRE(oh.get_position().avg_filled_price == 40);
        REQUIRE(oh.get_position().total_volume == 100);
        REQUIRE((oh.get_position().total_commission > 1.9999999 &&
                 oh.get_position().total_commission < 2.0000001));
        REQUIRE((oh.get_position().total_theo_commission > 1.9999999 &&
                 oh.get_position().total_theo_commission < 2.0000001));
        REQUIRE(oh.get_position().realized_pnl == (30-19)*20*3 + (40-19)*20*3);
        REQUIRE(oh.get_position().theo_r_pnl == (30-25)*20*3 + (40-25)*20*3);
        td->on_order(0, order_result_t::PARTIAL, -20, 0, 30, true);
        REQUIRE(oh.get_order_number() == 1);
    }
}

TEST_CASE("order_handler_t batch cancel sends ABT_ORD", "[order_handler]")
{
    auto td = make_shared<fake_td_t>();
    auto fake_md = make_shared<fake_md_t>();
    shared_ptr<position_monitor_t> pm(new position_monitor_t("c", "fixed", 0.02, 2, 3));
    auto poh = make_shared<order_handler_t>(
            "c",
            "c log",
            2,
            pm,
            td,
            fake_md);
    order_handler_t& oh = *poh;
    ploutus::types::market_data_t md;
    msg_t msg{msg_t::ACK_MKT, &md};
    oh.recv(msg);
    md.bid[0].volume = md.ask[0].volume = 1;
    md.bid[0].price = md.ask[0].price = 30;
    msg.type = msg_t::PUB_MKT;
    oh.recv(msg);

    place_order_t place;
    cancel_order_t abort;

    SECTION("cancel_all_bids sends ABT then skips re-cancel")
    {
        oh.gfd_limit_order(12345, 100, 25);
        REQUIRE(td->dequeue(place));
        REQUIRE(oh.has_bid());
        REQUIRE(oh.get_cancel_count() == 0);

        oh.cancel_all_bids();
        REQUIRE(td->dequeue(abort));
        REQUIRE(abort.local_id() == 0);
        REQUIRE(oh.get_cancel_count() == 1);
        REQUIRE(!td->dequeue(abort));

        oh.cancel_all_bids();
        REQUIRE(!td->dequeue(abort));
        REQUIRE(oh.get_cancel_count() == 1);

        oh.cancel_limit_order(0);
        REQUIRE(!td->dequeue(abort));
        REQUIRE(oh.get_cancel_count() == 1);
    }

    SECTION("cancel_all_asks sends ABT then skips re-cancel")
    {
        oh.gfd_limit_order(12345, -100, 35);
        REQUIRE(td->dequeue(place));
        REQUIRE(oh.has_ask());
        REQUIRE(oh.get_cancel_count() == 0);

        oh.cancel_all_asks();
        REQUIRE(td->dequeue(abort));
        REQUIRE(abort.local_id() == 0);
        REQUIRE(oh.get_cancel_count() == 1);
        REQUIRE(!td->dequeue(abort));

        oh.cancel_all_asks();
        REQUIRE(!td->dequeue(abort));
        REQUIRE(oh.get_cancel_count() == 1);
    }

    SECTION("cancel_orders sends ABT then skips re-cancel")
    {
        oh.gfd_limit_order(12345, 100, 25);
        REQUIRE(td->dequeue(place));
        REQUIRE(oh.has_bid());

        oh.cancel_bid_orders(20);
        REQUIRE(td->dequeue(abort));
        REQUIRE(abort.local_id() == 0);
        REQUIRE(oh.get_cancel_count() == 1);
        REQUIRE(!td->dequeue(abort));

        oh.cancel_bid_orders(20);
        REQUIRE(!td->dequeue(abort));
        REQUIRE(oh.get_cancel_count() == 1);
    }
}

TEST_CASE("order_handler_t reject rolls back theoretical position", "[order_handler]")
{
    auto td = make_shared<fake_td_t>();
    auto fake_md = make_shared<fake_md_t>();

    shared_ptr<position_monitor_t> pm(
        new position_monitor_t("c", "fixed", 0.02, 2, 3));

    auto poh = make_shared<order_handler_t>(
            "c",
            "c log",
            2,
            pm,
            td,
            fake_md);

    order_handler_t& oh = *poh;

    ploutus::types::market_data_t md;
    msg_t msg{msg_t::ACK_MKT, &md};
    oh.recv(msg);

    md.bid[0].volume = md.ask[0].volume = 1;
    md.bid[0].price = md.ask[0].price = 30;

    oh.gfd_limit_order(12345, 100, 25);

    REQUIRE(oh.get_position().current_position == 0);
    REQUIRE(oh.get_position().theo_position == 100);

    order_result_t reject;
    reject.set_local_id(0);
    reject.set_contract("c");
    reject.set_status(order_result_t::REJECT);
    reject.set_reason(order_result_t::SELF_TRADE);
    reject.set_done(true);
    reject.set_target_px(25.0);
    reject.set_target_vo(100);
    reject.set_remain_volume(0);
    reject.set_filled_volume(0);
    reject.set_cancel_volume(0);
    reject.set_time_condition(place_order_t::GFD);

    msg_t reject_msg{msg_t::ORD_STS, &reject};
    oh.recv(reject_msg);

    REQUIRE(oh.get_position().current_position == 0);
    REQUIRE(oh.get_position().theo_position == 0);
    REQUIRE(oh.get_order_number() == 1);
}

TEST_CASE("order_handler_t processes reject before market data", "[order_handler]")
{
    auto td = make_shared<fake_td_t>();
    auto fake_md = make_shared<fake_md_t>();

    shared_ptr<position_monitor_t> pm(
        new position_monitor_t("c", "fixed", 0.02, 2, 3));

    auto poh = make_shared<order_handler_t>(
            "c",
            "c log",
            2,
            pm,
            td,
            fake_md);

    order_handler_t& oh = *poh;

    oh.gfd_limit_order(12345, 100, 25);

    REQUIRE(oh.get_position().current_position == 0);
    REQUIRE(oh.get_position().theo_position == 100);

    order_result_t reject;
    reject.set_local_id(0);
    reject.set_contract("c");
    reject.set_status(order_result_t::REJECT);
    reject.set_reason(order_result_t::SELF_TRADE);
    reject.set_done(true);
    reject.set_target_px(25.0);
    reject.set_target_vo(100);
    reject.set_remain_volume(0);
    reject.set_filled_volume(0);
    reject.set_cancel_volume(0);
    reject.set_time_condition(place_order_t::GFD);

    msg_t reject_msg{msg_t::ORD_STS, &reject};
    oh.recv(reject_msg);

    REQUIRE(oh.get_position().current_position == 0);
    REQUIRE(oh.get_position().theo_position == 0);
    REQUIRE(oh.get_order_number() == 1);
}
