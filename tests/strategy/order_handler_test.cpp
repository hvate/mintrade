/*
 * Unit tests for strategy order_handler_t.
 */

#include "td_fake.h"
#include "md/md_fake.h"

#include <types/market_data_t.h>
#include <protobuf/order_t.pb.h>
#include <ploutus/protobuf/msg_t.h>
#include "pricer/strategy/order_handler_t.h"

#include <memory>
#include <string>
#include <vector>
#include <catch.hpp>

using namespace std;
using namespace ploutus::i;
using namespace ploutus::protobuf;
using namespace ploutus::pricer::strategy;

using fake_md_t = fake::md_exchange_t;
using fake_td_t = strategy::fake::td_exchange_t;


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

namespace
{
    /** 只记录 ABT_ORD 的 Ts 替身：回报由测试直接喂给 order_handler_t::recv。 */
    class cancel_recorder_t : public sender_i
    {
        public:
            void send(msg_t& msg, std::shared_ptr<receptor_i>) override
            {
                if (msg.type == msg_t::ABT_ORD)
                {
                    cancels.push_back(*static_cast<const cancel_order_t*>(msg.buf));
                }
            }

            std::vector<cancel_order_t> cancels;
    };

    /** 还挂着的 GFD 买单的非终态回报（3 手，已成交 filled，剩余 3 - filled）。 */
    order_result_t live_gfd_report(uint64_t id, order_result_t::status_t status, int64_t filled, int64_t fill_now)
    {
        order_result_t result;
        result.set_local_id(id);
        result.set_exchange_id("E" + std::to_string(id));
        result.set_contract("c");
        result.set_status(status);
        result.set_done(false);
        result.set_direction(place_order_t::OPEN);
        result.set_time_condition(place_order_t::GFD);
        result.set_target_px(25);
        result.set_target_vo(3);
        result.set_filled_volume(filled);
        result.set_cancel_volume(0);
        result.set_remain_volume(3 - filled);
        result.set_volume(fill_now);
        result.set_cancel(0);
        result.set_price(25);
        return result;
    }
}

// CTP 下 GFD 单进场即部分成交时，第一条带 OrderSysID 的回报就是 PARTIAL（td_exchange_t 里 ACCEPT / PARTIAL 二选一），
// 成交回报也可能先于委托回报到达，策略看到的第一条都不是 ACCEPT。
// 以前这种单子不进挂单表：stop 时 cancel_all_orders 漏撤，单独撤它也只打一条 ERROR 就返回，余量留在柜台上。
TEST_CASE("order_handler_t can cancel an order whose first report is PARTIAL", "[order_handler]")
{
    auto ts = make_shared<cancel_recorder_t>();
    shared_ptr<position_monitor_t> pm(new position_monitor_t("c", "fixed", 0.02, 2, 3));
    auto oh = make_shared<order_handler_t>("c", "c log", 2, pm, ts, nullptr);

    ploutus::types::market_data_t md;
    md.bid[0].volume = md.ask[0].volume = 1;
    md.bid[0].price = md.ask[0].price = 30;
    oh->recv(msg_t{msg_t::ACK_MKT, &md});

    auto partial = live_gfd_report(77, order_result_t::PARTIAL, 1, 1);
    oh->recv(msg_t{msg_t::ORD_STS, &partial});
    REQUIRE(oh->has_bid());

    SECTION("cancel_all_orders cancels it")
    {
        oh->cancel_all_orders();
        REQUIRE(ts->cancels.size() == 1);
        REQUIRE(ts->cancels[0].local_id() == 77);
        REQUIRE(ts->cancels[0].exchange_id() == "E77");
    }

    SECTION("cancel_limit_order cancels it once")
    {
        oh->cancel_limit_order(77);
        oh->cancel_limit_order(77);
        REQUIRE(ts->cancels.size() == 1);
        REQUIRE(ts->cancels[0].local_id() == 77);
    }

    SECTION("a later report keeps the cancel in flight")
    {
        oh->cancel_limit_order(77);
        auto more = live_gfd_report(77, order_result_t::PARTIAL, 2, 1);
        oh->recv(msg_t{msg_t::ORD_STS, &more});
        // 撤单还在路上，后来的成交回报不能把"已发撤单"标记清掉，否则会重复撤
        oh->cancel_all_orders();
        REQUIRE(ts->cancels.size() == 1);
    }

    SECTION("the order leaves the book once done")
    {
        auto done = live_gfd_report(77, order_result_t::FILLED, 3, 2);
        done.set_remain_volume(0);
        done.set_done(true);
        oh->recv(msg_t{msg_t::ORD_STS, &done});
        REQUIRE_FALSE(oh->has_bid());
        oh->cancel_all_orders();
        REQUIRE(ts->cancels.empty());
    }
}
