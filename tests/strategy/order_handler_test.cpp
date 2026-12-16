/*
 * Unit tests for strategy order_handler_t.
 */

#include "td_fake.h"
#include "md/md_fake.h"

#include <types/market_data_t.h>
#include <protobuf/order_t.pb.h>
#include <ploutus/protobuf/msg_t.h>
#include "pricer/strategy/order_handler_t.h"
#include <ploutus/log/logger_t.h>

#include <chrono>
#include <cstdio>
#include <fstream>
#include <limits>
#include <memory>
#include <sstream>
#include <string>
#include <thread>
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

        td->on_order(0, order_result_t::CANCEL, 0, 60, NAN, true);   // 余下 60 手撤单，买单完结
        REQUIRE(oh.get_position().theo_position == 0);
        REQUIRE(oh.get_order_number() == 1);

        // 卖 60 手、委托价 30：两笔成交（30、40）的理论价都是这张卖单的委托价 30
        oh.gfd_limit_order(12346, -60, 30);
        td->on_order(1, order_result_t::PARTIAL, -20, 0, 30, false);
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

        td->on_order(1, order_result_t::FILLED, -40, 0, 40, true);
        REQUIRE(oh.get_position().current_position == -20);
        REQUIRE(oh.get_position().avg_filled_price == 40);
        REQUIRE(oh.get_position().avg_target_price == 30);
        REQUIRE(oh.get_position().total_volume == 100);
        REQUIRE((oh.get_position().total_commission > 1.9999999 &&
                 oh.get_position().total_commission < 2.0000001));
        REQUIRE((oh.get_position().total_theo_commission > 1.9999999 &&
                 oh.get_position().total_theo_commission < 2.0000001));
        REQUIRE(oh.get_position().realized_pnl == (30-19)*20*3 + (40-19)*20*3);
        REQUIRE(oh.get_position().theo_r_pnl == (30-25)*20*3 + (30-25)*20*3);
        REQUIRE(oh.get_order_number() == 2);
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

// 策略被拒后每个 tick 重发同样的单：每笔拒单照常处理（理论持仓回滚、单数递增），[order_rejected] 日志按原因 10 秒内只打一条
TEST_CASE("order_handler_t throttles repeated reject logs", "[order_handler]")
{
    const string path = "order_handler_reject_log_test.log";
    std::remove(path.c_str());
    ploutus::log::logger_t::reset(path, ploutus::log::logger_t::level_t::INFO);

    auto td = make_shared<fake_td_t>();
    auto fake_md = make_shared<fake_md_t>();
    shared_ptr<position_monitor_t> pm(new position_monitor_t("c", "fixed", 0.02, 2, 3));
    auto poh = make_shared<order_handler_t>("c", "c log", 2, pm, td, fake_md);
    order_handler_t& oh = *poh;

    ploutus::types::market_data_t md;
    msg_t msg{msg_t::ACK_MKT, &md};
    oh.recv(msg);
    md.bid[0].volume = md.ask[0].volume = 1;
    md.bid[0].price = md.ask[0].price = 30;

    for (uint64_t local_id = 0; local_id < 3; ++local_id)
    {
        oh.gfd_limit_order(12345, 100, 25);
        REQUIRE(oh.get_position().theo_position == 100);

        order_result_t reject;
        reject.set_local_id(local_id);
        reject.set_contract("c");
        reject.set_status(order_result_t::REJECT);
        reject.set_reason(order_result_t::EXCEED_ORDER_LIMIT);
        reject.set_done(true);
        reject.set_target_px(25.0);
        reject.set_target_vo(100);
        reject.set_remain_volume(0);
        reject.set_filled_volume(0);
        reject.set_cancel_volume(0);
        reject.set_time_condition(place_order_t::GFD);
        msg_t reject_msg{msg_t::ORD_STS, &reject};
        oh.recv(reject_msg);
        REQUIRE(oh.get_position().theo_position == 0);
    }
    REQUIRE(oh.get_order_number() == 3);

    // 日志由后台线程写：打一行标记，等它落盘，之前的日志也都在文件里了
    PLOUTUS_LOGI("[test] order handler reject marker");
    string content;
    const auto deadline = chrono::steady_clock::now() + chrono::seconds(2);
    while (content.find("[test] order handler reject marker") == string::npos && chrono::steady_clock::now() < deadline)
    {
        ploutus::log::logger_t::print("", ploutus::log::logger_t::level_t::NONE);
        this_thread::sleep_for(chrono::milliseconds(5));
        ifstream in(path);
        stringstream buffer;
        buffer << in.rdbuf();
        content = buffer.str();
    }
    REQUIRE(content.find("[test] order handler reject marker") != string::npos);

    size_t logged = 0;
    const string needle = "[order_rejected] order_num=";
    for (auto at = content.find(needle); at != string::npos; at = content.find(needle, at + 1)) ++logged;
    CHECK(logged == 1u);
    CHECK(content.find("suppressed=0") != string::npos);

    ploutus::log::logger_t::reset("", ploutus::log::logger_t::level_t::INFO);
    std::remove(path.c_str());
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
    // 只记录 ABT_ORD 的 Ts 替身：回报由测试直接喂给 order_handler_t::recv。
    class cancel_recorder_t : public sender_i
    {
        public:
            void send(msg_t& msg, std::shared_ptr<receptor_i>) override
            {
                if (msg.type == msg_t::ABT_ORD) cancels.push_back(*static_cast<const cancel_order_t*>(msg.buf));
            }

            std::vector<cancel_order_t> cancels;
    };

    // 还挂着的 GFD 买单的非终态回报（3 手，已成交 filled，剩余 3 - filled）。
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
// 这种单子也要进挂单表：否则 stop 时 cancel_all_orders 漏撤，单独也撤不掉，余量留在柜台上。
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

namespace
{
    // 发出去的单不回报的 Ts 替身：PLC_ORD / ABT_ORD 都只记录，回报由测试直接喂给 order_handler_t::recv。
    class silent_ts_t : public sender_i
    {
        public:
            void send(msg_t& msg, std::shared_ptr<receptor_i>) override
            {
                if (msg.type == msg_t::PLC_ORD)
                {
                    places.push_back(*static_cast<const place_order_t*>(msg.buf));
                }
                else if (msg.type == msg_t::ABT_ORD)
                {
                    cancels.push_back(*static_cast<const cancel_order_t*>(msg.buf));
                }
            }

            std::vector<place_order_t> places;
            std::vector<cancel_order_t> cancels;
    };

    // GFD 单的回报：target 带符号，status 为 ACCEPT 时 filled / cancel 都是 0。
    order_result_t gfd_report(uint64_t id, order_result_t::status_t status, int64_t target, double price,
                              int64_t filled = 0, int64_t cancelled = 0, bool done = false)
    {
        order_result_t result;
        result.set_local_id(id);
        result.set_exchange_id("E" + std::to_string(id));
        result.set_contract("c");
        result.set_status(status);
        result.set_done(done);
        result.set_direction(place_order_t::OPEN);
        result.set_time_condition(place_order_t::GFD);
        result.set_target_px(price);
        result.set_target_vo(target);
        result.set_filled_volume(filled);
        result.set_cancel_volume(cancelled);
        result.set_remain_volume(done ? 0 : target - filled - cancelled);
        result.set_volume(0);
        result.set_cancel(cancelled);
        result.set_price(price);
        return result;
    }
}

// Ts 先收单、后分配回报，策略在第一条回报到达前不知道单号，单子也不在挂单表里。
// cancel_all_orders 要连还没确认的单一起撤：只撤挂单表的话，刚发出的单撤不到，回报到了也没人再撤，会留下反向挂单。
TEST_CASE("order_handler_t cancels orders that were not confirmed when cancel_all_orders ran", "[order_handler]")
{
    auto ts = make_shared<silent_ts_t>();
    shared_ptr<position_monitor_t> pm(new position_monitor_t("c", "fixed", 0.02, 2, 3));
    auto oh = make_shared<order_handler_t>("c", "c log", 2, pm, ts, nullptr);

    ploutus::types::market_data_t md;
    md.bid[0].volume = md.ask[0].volume = 1;
    md.bid[0].price = md.ask[0].price = 30;
    oh->recv(msg_t{msg_t::ACK_MKT, &md});

    REQUIRE(oh->gfd_limit_order(100, 2, 25));
    REQUIRE(ts->places.size() == 1);
    REQUIRE(ts->places[0].logical_id() == 1);
    REQUIRE_FALSE(oh->has_bid());
    REQUIRE(oh->open_buy_volume() == 2);
    REQUIRE(oh->open_sell_volume() == 0);

    oh->cancel_all_orders();
    REQUIRE(ts->cancels.empty());   // 还没有单号，撤不了

    SECTION("the cancel goes out when the order is confirmed")
    {
        auto accept = gfd_report(7, order_result_t::ACCEPT, 2, 25);
        accept.set_logical_id(1);
        oh->recv(msg_t{msg_t::ORD_STS, &accept});
        REQUIRE(ts->cancels.size() == 1);
        REQUIRE(ts->cancels[0].local_id() == 7);
        REQUIRE(oh->open_buy_volume() == 2);   // 撤单回来之前仍可能成交

        auto cancelled = gfd_report(7, order_result_t::CANCEL, 2, 25, 0, 2, true);
        cancelled.set_logical_id(1);
        oh->recv(msg_t{msg_t::ORD_STS, &cancelled});
        REQUIRE(oh->open_buy_volume() == 0);
        REQUIRE(oh->get_position().theo_position == 0);
    }

    SECTION("an order sent after cancel_all_orders is left alone")
    {
        oh->gfd_limit_order(200, -2, 35);
        REQUIRE(ts->places[1].logical_id() == 2);
        REQUIRE(oh->open_sell_volume() == 2);

        auto first = gfd_report(7, order_result_t::ACCEPT, 2, 25);
        first.set_logical_id(1);
        oh->recv(msg_t{msg_t::ORD_STS, &first});
        auto second = gfd_report(8, order_result_t::ACCEPT, -2, 35);
        second.set_logical_id(2);
        oh->recv(msg_t{msg_t::ORD_STS, &second});
        REQUIRE(ts->cancels.size() == 1);
        REQUIRE(ts->cancels[0].local_id() == 7);
        REQUIRE(oh->open_sell_volume() == 2);
    }

    // Ts 本地拒单不等柜台，会越过前一张单的柜台确认先到：按先后对就会把撤单落到后发的单上，先发的单留在柜台
    SECTION("a later order confirmed first does not take the pending cancel")
    {
        oh->gfd_limit_order(200, -2, 35);

        auto second = gfd_report(8, order_result_t::ACCEPT, -2, 35);
        second.set_logical_id(2);
        oh->recv(msg_t{msg_t::ORD_STS, &second});
        REQUIRE(ts->cancels.empty());
        REQUIRE(oh->open_buy_volume() == 2);
        REQUIRE(oh->open_sell_volume() == 2);

        auto first = gfd_report(7, order_result_t::ACCEPT, 2, 25);
        first.set_logical_id(1);
        oh->recv(msg_t{msg_t::ORD_STS, &first});
        REQUIRE(ts->cancels.size() == 1);
        REQUIRE(ts->cancels[0].local_id() == 7);
    }

    SECTION("a report without logical_id falls back to send order")
    {
        oh->gfd_limit_order(200, -2, 35);

        auto first = gfd_report(7, order_result_t::ACCEPT, 2, 25);
        oh->recv(msg_t{msg_t::ORD_STS, &first});
        REQUIRE(ts->cancels.size() == 1);
        REQUIRE(ts->cancels[0].local_id() == 7);
        REQUIRE(oh->open_buy_volume() == 2);
        REQUIRE(oh->open_sell_volume() == 2);
    }

    SECTION("an order whose first report is partial is cancelled at once")
    {
        auto partial = gfd_report(7, order_result_t::PARTIAL, 2, 25, 1);
        partial.set_logical_id(1);
        oh->recv(msg_t{msg_t::ORD_STS, &partial});
        REQUIRE(ts->cancels.size() == 1);
        REQUIRE(ts->cancels[0].local_id() == 7);
        REQUIRE(oh->open_buy_volume() == 1);
    }

    SECTION("a rejected order uses up its pending cancel")
    {
        auto reject = gfd_report(7, order_result_t::REJECT, 2, 25, 0, 0, true);
        reject.set_logical_id(1);
        oh->recv(msg_t{msg_t::ORD_STS, &reject});
        REQUIRE(oh->open_buy_volume() == 0);

        oh->gfd_limit_order(300, 2, 25);
        auto accept = gfd_report(9, order_result_t::ACCEPT, 2, 25);
        accept.set_logical_id(2);
        oh->recv(msg_t{msg_t::ORD_STS, &accept});
        REQUIRE(ts->cancels.empty());
        REQUIRE(oh->open_buy_volume() == 2);
    }

    SECTION("an order filled on its first report needs no cancel")
    {
        auto filled = gfd_report(7, order_result_t::FILLED, 2, 25, 2, 0, true);
        filled.set_logical_id(1);
        oh->recv(msg_t{msg_t::ORD_STS, &filled});
        REQUIRE(ts->cancels.empty());
        REQUIRE(oh->open_buy_volume() == 0);
    }
}

// 已经认领过、也已离开挂单表的单再来一条回报，不能当成别的未确认单的第一条回报
TEST_CASE("order_handler_t ignores a late report of an order already confirmed", "[order_handler]")
{
    auto ts = make_shared<silent_ts_t>();
    shared_ptr<position_monitor_t> pm(new position_monitor_t("c", "fixed", 0.02, 2, 3));
    auto oh = make_shared<order_handler_t>("c", "c log", 2, pm, ts, nullptr);

    ploutus::types::market_data_t md;
    md.bid[0].volume = md.ask[0].volume = 1;
    md.bid[0].price = md.ask[0].price = 30;
    oh->recv(msg_t{msg_t::ACK_MKT, &md});

    oh->gfd_limit_order(100, 2, 25);
    auto accept = gfd_report(7, order_result_t::ACCEPT, 2, 25);
    accept.set_logical_id(1);
    oh->recv(msg_t{msg_t::ORD_STS, &accept});
    auto filled = gfd_report(7, order_result_t::FILLED, 2, 25, 2, 0, true);
    filled.set_logical_id(1);
    oh->recv(msg_t{msg_t::ORD_STS, &filled});
    REQUIRE_FALSE(oh->has_bid());

    oh->gfd_limit_order(200, 3, 24);
    REQUIRE(oh->open_buy_volume() == 3);

    auto late = gfd_report(7, order_result_t::CANCEL, 2, 25, 2, 0, true);
    late.set_logical_id(1);
    oh->recv(msg_t{msg_t::ORD_STS, &late});
    REQUIRE(oh->open_buy_volume() == 3);

    // 后发的单还在未确认里：cancel_all_orders 要等它的第一条回报来撤
    oh->cancel_all_orders();
    auto second = gfd_report(9, order_result_t::ACCEPT, 3, 24);
    second.set_logical_id(2);
    oh->recv(msg_t{msg_t::ORD_STS, &second});
    REQUIRE(ts->cancels.size() == 1);
    REQUIRE(ts->cancels[0].local_id() == 9);
}

TEST_CASE("order_handler_t drops new orders while the Td is not logged in", "[order_handler][td_session]")
{
    auto td = make_shared<fake_td_t>();
    auto fake_md = make_shared<fake_md_t>();
    shared_ptr<position_monitor_t> pm(new position_monitor_t("c", "fixed", 0.02, 2, 3));
    auto poh = make_shared<order_handler_t>("c", "c log", 2, pm, td, fake_md);
    order_handler_t& oh = *poh;

    ploutus::types::market_data_t md;
    msg_t md_msg{msg_t::ACK_MKT, &md};
    oh.recv(md_msg);
    md.bid[0].volume = md.ask[0].volume = 1;
    md.bid[0].price = md.ask[0].price = 30;

    td_session_t session;
    session.set_state(td_session_t::DISCONNECTED);
    msg_t session_msg{msg_t::TD_SESSION, &session};
    oh.recv(session_msg);
    CHECK_FALSE(oh.td_connected());

    // 理论持仓不动，柜台也收不到
    CHECK_FALSE(oh.gfd_limit_order(12345, 10, 25));
    CHECK(oh.get_position().theo_position == 0);
    place_order_t sent;
    CHECK_FALSE(td->dequeue(sent));

    session.set_state(td_session_t::LOGGED_IN);
    oh.recv(session_msg);
    CHECK(oh.td_connected());
    oh.gfd_limit_order(12346, 10, 25);
    CHECK(oh.get_position().theo_position == 10);
    REQUIRE(td->dequeue(sent));
    CHECK(sent.volume() == 10);
}

TEST_CASE("order_handler_t pauses on a TD_DISCONNECTED reject before any TD_SESSION", "[order_handler][td_session]")
{
    auto td = make_shared<fake_td_t>();
    auto fake_md = make_shared<fake_md_t>();
    shared_ptr<position_monitor_t> pm(new position_monitor_t("c", "fixed", 0.02, 2, 3));
    auto poh = make_shared<order_handler_t>("c", "c log", 2, pm, td, fake_md);
    order_handler_t& oh = *poh;

    ploutus::types::market_data_t md;
    msg_t md_msg{msg_t::ACK_MKT, &md};
    oh.recv(md_msg);
    md.bid[0].volume = md.ask[0].volume = 1;
    md.bid[0].price = md.ask[0].price = 30;

    oh.gfd_limit_order(12345, 100, 25);
    REQUIRE(oh.get_position().theo_position == 100);

    order_result_t reject;
    reject.set_local_id(0);
    reject.set_contract("c");
    reject.set_status(order_result_t::REJECT);
    reject.set_reason(order_result_t::TD_DISCONNECTED);
    reject.set_done(true);
    reject.set_target_px(25.0);
    reject.set_target_vo(100);
    reject.set_remain_volume(0);
    reject.set_filled_volume(0);
    reject.set_cancel_volume(0);
    reject.set_time_condition(place_order_t::GFD);
    msg_t reject_msg{msg_t::ORD_STS, &reject};
    oh.recv(reject_msg);

    CHECK(oh.get_position().theo_position == 0);
    CHECK_FALSE(oh.td_connected());
    place_order_t sent;
    REQUIRE(td->dequeue(sent));   // 被拒的那一笔
    oh.gfd_limit_order(12346, 100, 25);
    CHECK_FALSE(td->dequeue(sent));
    CHECK(oh.get_position().theo_position == 0);
}

namespace
{
    class limit_recorder_t final : public sender_i
    {
        public:
            void send(msg_t& msg, shared_ptr<receptor_i>) override
            {
                types.push_back(msg.type);
                if (msg.type == msg_t::PRC_LMT) limits.push_back(*static_cast<const price_limit_t*>(msg.buf));

                if (msg.type == msg_t::PLC_ORD) places.push_back(*static_cast<const place_order_t*>(msg.buf));
            }

            vector<int> types;
            vector<price_limit_t> limits;
            vector<place_order_t> places;
    };
} // namespace

TEST_CASE("order_handler_t clamps prices to the daily limits and tells Ts once per change", "[order_handler][price_limit]")
{
    auto ts = make_shared<limit_recorder_t>();
    auto fake_md = make_shared<fake_md_t>();
    shared_ptr<position_monitor_t> pm(new position_monitor_t("c", "fixed", 0.02, 2, 3));
    auto oh = make_shared<order_handler_t>("c", "c log", 2, pm, ts, fake_md);

    ploutus::types::market_data_t md;
    msg_t md_msg{msg_t::ACK_MKT, &md};
    oh->recv(md_msg);
    md.bid[0].volume = md.ask[0].volume = 1;
    md.bid[0].price = 98;
    md.ask[0].price = 100;
    md.max_price = 102;
    md.min_price = 96;
    md_msg.type = msg_t::PUB_MKT;
    oh->recv(md_msg);

    // IOC 买：卖一 100 + 2 跳 = 104，高于涨停 102，截到 102；先发 PRC_LMT 再发单
    REQUIRE(oh->smart_market_order(1, 1));
    REQUIRE((ts->types == vector<int>{ msg_t::PRC_LMT, msg_t::PLC_ORD }));
    CHECK(ts->limits[0].contract() == "c");
    CHECK(ts->limits[0].max_price() == 102);
    CHECK(ts->limits[0].min_price() == 96);
    CHECK(ts->places[0].price() == 102);

    // IOC 卖：买一 98 - 2 跳 = 94，低于跌停 96，截到 96；涨跌停没变不再发
    REQUIRE(oh->smart_market_order(2, -1));
    CHECK(ts->places[1].price() == 96);
    CHECK(ts->limits.size() == 1);

    // 买价低于跌停这一侧不截，交给 Ts 拒
    REQUIRE(oh->gfd_limit_order(3, 1, 90));
    CHECK(ts->places[2].price() == 90);

    // 换交易日涨跌停变了：再发一次，104 在界内不截
    md.max_price = 110;
    md.min_price = 90;
    oh->recv(md_msg);
    REQUIRE(oh->smart_market_order(4, 1));
    REQUIRE(ts->limits.size() == 2);
    CHECK(ts->limits[1].max_price() == 110);
    CHECK(ts->places[3].price() == 104);

    // 行情没有可用的涨跌停（CTP 给 DBL_MAX）：不截、不发
    md.max_price = std::numeric_limits<double>::max();
    oh->recv(md_msg);
    md.ask[0].price = 120;
    REQUIRE(oh->smart_market_order(5, 1));
    CHECK(ts->limits.size() == 2);
    CHECK(ts->places[4].price() == 124);
}
