/*
 * Unit tests for the Ts order journal and restart recovery (order_journal_t / trade_server_t::claim_orders).
 */

#include "config_fake.h"

#include <protobuf/order_t.pb.h>
#include <protobuf/query_t.pb.h>
#include <ploutus/trade/server/trade_server_t.h>
#include <ploutus/trade/order/order_journal_t.h>
#include <ploutus/interface/order_owner_name_i.h>
#include <ploutus/interface/external_order_source_i.h>
#include <ploutus/interface/order_ref_source_i.h>
#include <ploutus/pricer/strategy/order_handler_t.h>
#include <ploutus/pricer/strategy/position_monitor_t.h>
#include "pricer/strategy/regression_t.h"
#include "../strategy/regression_fixture.h"

#include <cstdio>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include <unistd.h>
#include <catch.hpp>

using namespace std;
using namespace ploutus;
using namespace ploutus::i;
using namespace ploutus::trade;
using namespace ploutus::protobuf;

using fake::config_t;

namespace
{
    // 带名字的策略：Ts 用名字记流水、重启后按名字认领
    class named_strategy_t final : public receptor_i, public order_owner_name_i
    {
        public:
            explicit named_strategy_t(string name) : name_(std::move(name)) {}

            void recv(const msg_t& msg) override
            {
                if (msg.type == msg_t::ORD_STS) results.push_back(*static_cast<const order_result_t*>(msg.buf));
            }

            string order_owner_name() const override { return name_; }

            vector<order_result_t> results;

        private:
            string name_;
    };

    // 下单回 NEW + ACCEPT（silent 时不回，模拟发出后进程马上崩溃），记下撤单与查询；可推送外部委托回报
    class recovery_td_t : public sender_i, public external_order_source_i
    {
        public:
            void send(msg_t& req, shared_ptr<receptor_i> receptor) override
            {
                if (req.type == msg_t::PLC_ORD)
                {
                    const auto& place = *static_cast<place_order_t*>(req.buf);
                    last_td_id = place.has_td_ref() ? place.td_ref() : ++next_td_id_;
                    recipients[last_td_id] = receptor;
                    if (silent) return;

                    order_result_t result;
                    result.set_local_id(last_td_id);
                    result.set_contract(place.contract());
                    result.set_exchange_id("");
                    result.set_status(order_result_t::NEW);
                    result.set_done(false);
                    result.set_direction(place.direction());
                    result.set_time_condition(place.time_condition());
                    result.set_target_px(place.price());
                    result.set_target_vo(place.volume());
                    result.set_price(place.price());
                    result.set_remain_volume(place.volume());
                    result.set_filled_volume(0);
                    result.set_cancel_volume(0);
                    receptor->recv(msg_t{msg_t::ORD_STS, &result});
                    result.set_status(order_result_t::ACCEPT);
                    result.set_broker_session(session);
                    receptor->recv(msg_t{msg_t::ORD_STS, &result});
                }
                else if (req.type == msg_t::EXT_ABT)
                {
                    ext_cancels.push_back(static_cast<cancel_order_t*>(req.buf)->exchange_id());
                    ext_cancel_local_ids.push_back(static_cast<cancel_order_t*>(req.buf)->local_id());
                    ext_cancel_receptor = receptor;
                }
                else if (req.type == msg_t::ABT_ORD)
                {
                    ++cancels;
                }
                else if (req.type == msg_t::QUE_ORD)
                {
                    query_kinds.push_back(static_cast<query_order_t*>(req.buf)->kind());
                }
            }

            void set_external_order_receptor(const shared_ptr<receptor_i>& receptor) override
            {
                listener_ = receptor;
            }

            void report(order_result_t& result)
            {
                recipients.at(result.local_id())->recv(msg_t{msg_t::ORD_STS, &result});
            }

            void push_external(order_result_t& result)
            {
                auto listener = listener_.lock();
                REQUIRE(listener);
                listener->recv(msg_t{msg_t::ORD_STS, &result});
            }

            string session = "20261209/1/7";
            bool silent = false;
            uint64_t last_td_id = 0;
            int cancels = 0;
            vector<string> ext_cancels;
            vector<uint64_t> ext_cancel_local_ids;
            shared_ptr<receptor_i> ext_cancel_receptor;
            vector<query_order_t::type_t> query_kinds;
            map<uint64_t, shared_ptr<receptor_i>> recipients;

        protected:
            uint64_t next_td_id_ = 1000;

        private:
            weak_ptr<receptor_i> listener_;
    };

    // 能在发单前预取柜台单号的 Td（如 CTP）
    class reserving_td_t final : public recovery_td_t, public order_ref_source_i
    {
        public:
            bool reserve_order_ref(uint64_t& td_id, string& out) override
            {
                td_id = ++next_td_id_;
                out = session;
                return true;
            }
    };

    vector<string> journal_lines(const string& path, const string& event)
    {
        vector<string> lines;
        ifstream in(path);
        string line;
        while (getline(in, line))
        {
            if (line.compare(0, event.size() + 1, event + " ") == 0) lines.push_back(line);
        }
        return lines;
    }

    string temp_journal_path(const char* name)
    {
        const string path = string("order_recovery_test_") + name + "_" + to_string(::getpid()) + ".log";
        std::remove(path.c_str());
        return path;
    }

    // 走完启动查询：持仓、资金、挂单快照
    void finish_startup(const shared_ptr<trade_server_t>& ts, const query_placeorder_t& orders)
    {
        ts->init_query();
        query_position_t position;
        position.set_succeed(true);
        msg_t pos = {msg_t::POS_STS, &position};
        ts->recv(pos);
        query_customercapital_t capital;
        capital.set_succeed(true);
        msg_t cap = {msg_t::CUSCAP_STS, &capital};
        ts->recv(cap);
        ts->wait_idle();

        msg_t open = {msg_t::PLCORD_STS, const_cast<query_placeorder_t*>(&orders)};
        ts->recv(open);
        ts->wait_idle();
    }

    place_order_t make_gfd_order(const string& contract, const int64_t volume, const double price)
    {
        place_order_t order;
        order.set_contract(contract);
        order.set_volume(volume);
        order.set_price(price);
        order.set_time_condition(place_order_t::GFD);
        return order;
    }

    struct claim_result_t
    {
        bool called = false;
        recovered_owner_state_t state;
    };

    shared_ptr<claim_result_t> claim(const shared_ptr<trade_server_t>& ts, const shared_ptr<named_strategy_t>& strat,
        const string& contract)
    {
        auto out = make_shared<claim_result_t>();
        ts->claim_orders(strat->order_owner_name(), contract, strat, [out](const recovered_owner_state_t& state)
        {
            out->called = true;
            out->state = state;
        });
        return out;
    }
} // namespace

TEST_CASE("order journal lines round trip into the last known order state", "[trade][journal]")
{
    map<uint64_t, journal_order_t> orders;
    REQUIRE(order_journal_t::apply_line("place ts_id=12 owner=rb_strat contract=rb1705 price=3500.5 volume=-5 direction=0 tc=1", orders));
    REQUIRE(order_journal_t::apply_line("bind ts_id=12 td_id=1003 session=", orders));
    REQUIRE(order_journal_t::apply_line("bind ts_id=12 td_id=1003 session=20261209/1/7", orders));
    REQUIRE(order_journal_t::apply_line("report ts_id=12 status=3 filled=-2 cancel=0 remain=-3 done=0 avg_px=3500.5 exch_id=E1", orders));
    REQUIRE_FALSE(order_journal_t::apply_line("garbage", orders));
    REQUIRE_FALSE(order_journal_t::apply_line("report ts_id=", orders));

    const auto& order = orders.at(12);
    REQUIRE(order.has_place);
    REQUIRE(order.owner == "rb_strat");
    REQUIRE(order.contract == "rb1705");
    REQUIRE(order.price == Approx(3500.5));
    REQUIRE(order.volume == -5);
    REQUIRE(order.td_id == 1003);
    REQUIRE(order.session == "20261209/1/7");
    REQUIRE(order.filled == -2);
    REQUIRE(order.remain == -3);
    REQUIRE(order.exch_id == "E1");
    REQUIRE_FALSE(order.done);

    REQUIRE(order_journal_t::clean("     123 456") == "123_456");
    REQUIRE(order_journal_t::clean("a=b") == "a_b");
}

TEST_CASE("order journal reads back what it wrote and appends after it", "[trade][journal]")
{
    const auto path = temp_journal_path("rw");
    {
        order_journal_t journal;
        REQUIRE(journal.open(path));
        REQUIRE(journal.orders().empty());
        journal.record_place(7, "my strat", make_gfd_order("rb1705", 3, 3500.0));
        journal.record_bind(7, 1001, "20261209/1/7");
        order_result_t result;
        result.set_status(order_result_t::PARTIAL);
        result.set_filled_volume(1);
        result.set_cancel_volume(0);
        result.set_remain_volume(2);
        result.set_done(false);
        result.set_exchange_id("      E7");
        journal.record_report(7, result);
    }
    {
        order_journal_t journal;
        REQUIRE(journal.open(path));
        REQUIRE(journal.max_ts_id() == 7);
        const auto& order = journal.orders().at(7);
        REQUIRE(order.owner == "my_strat");
        REQUIRE(order.time_condition == place_order_t::GFD);
        REQUIRE(order.filled == 1);
        REQUIRE(order.exch_id == "E7");
        journal.record_place(8, "s", make_gfd_order("rb1705", 1, 3500.0));
    }
    {
        order_journal_t journal;
        REQUIRE(journal.open(path));
        REQUIRE(journal.max_ts_id() == 8);
        REQUIRE(journal.orders().size() == 2);
    }
    std::remove(path.c_str());
}

TEST_CASE("order journal reads the Td order id from a place line written with a reserved order ref", "[trade][journal]")
{
    map<uint64_t, journal_order_t> orders;
    REQUIRE(order_journal_t::apply_line(
        "place ts_id=13 owner=s contract=rb1705 price=3500 volume=2 direction=0 tc=1 td_id=1004 session=20261209/1/7", orders));
    REQUIRE(orders.at(13).has_place);
    REQUIRE(orders.at(13).td_id == 1004);
    REQUIRE(orders.at(13).session == "20261209/1/7");

    const auto path = temp_journal_path("reserved");
    {
        order_journal_t journal;
        REQUIRE(journal.open(path));
        journal.record_place(14, "s", make_gfd_order("rb1705", 1, 3500.0), 1005, "20261209/1/7");
        journal.record_place(15, "s", make_gfd_order("rb1705", 1, 3500.0));
    }
    order_journal_t journal;
    REQUIRE(journal.open(path));
    REQUIRE(journal.orders().at(14).td_id == 1005);
    REQUIRE(journal.orders().at(14).session == "20261209/1/7");
    REQUIRE(journal.orders().at(15).td_id == 0);
    REQUIRE(journal.orders().at(15).session.empty());
    std::remove(path.c_str());
}

// Td 能预取单号时，单号和会话跟下单写在同一行、落盘一次，NEW 回报到了不再补写 bind 行
TEST_CASE("trade_server journals a reserved Td order id with the place line and writes no bind line", "[trade][journal]")
{
    config_t::init_conf();
    const auto path = temp_journal_path("no_bind");
    auto td = make_shared<reserving_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    REQUIRE(ts->open_journal(path));
    finish_startup(ts, query_placeorder_t());

    auto strat = make_shared<named_strategy_t>("rb_strat");
    auto order = make_gfd_order("rb1705", 2, 3500.0);
    order.set_td_ref(77);   // 策略带来的不算数
    msg_t request = {msg_t::PLC_ORD, &order};
    ts->send(request, strat);
    ts->wait_idle();
    REQUIRE(td->last_td_id == 1001);
    REQUIRE(strat->results.size() == 1);
    REQUIRE(strat->results.back().status() == order_result_t::ACCEPT);
    const auto ts_id = strat->results.back().local_id();

    // 柜台回报按预取的单号对回这笔单
    order_result_t fill;
    fill.set_local_id(1001);
    fill.set_contract("rb1705");
    fill.set_exchange_id("E1");
    fill.set_status(order_result_t::FILLED);
    fill.set_done(true);
    fill.set_target_px(3500.0);
    fill.set_target_vo(2);
    fill.set_filled_volume(2);
    fill.set_cancel_volume(0);
    fill.set_remain_volume(0);
    fill.set_avg_filled_px(3500.0);
    fill.set_broker_session(td->session);
    td->report(fill);
    ts->wait_idle();
    REQUIRE(strat->results.back().status() == order_result_t::FILLED);
    REQUIRE(strat->results.back().local_id() == ts_id);
    ts.reset();

    const auto places = journal_lines(path, "place");
    REQUIRE(places.size() == 1);
    REQUIRE(places[0].find(" td_id=1001 session=20261209/1/7") != string::npos);
    REQUIRE(journal_lines(path, "bind").empty());
    std::remove(path.c_str());
}

// 发出后、Td 还没回 NEW 进程就崩了：流水里只有 place 行。预取过单号的，重启后仍能按单号和会话在柜台找到这笔单
TEST_CASE("restart adopts an order sent just before a crash when its Td order id was reserved", "[trade][journal][recovery]")
{
    config_t::init_conf();
    const auto path = temp_journal_path("crash");
    uint64_t old_id = 0;
    {
        auto td = make_shared<reserving_td_t>();
        auto ts = trade_server_t::new_trade_server(td);
        REQUIRE(ts->open_journal(path));
        finish_startup(ts, query_placeorder_t());
        td->silent = true;
        auto strat = make_shared<named_strategy_t>("rb_strat");
        old_id = ts->submit_order(make_gfd_order("rb1705", 3, 3500.0), strat);
        ts->wait_idle();
        REQUIRE(old_id != 0);
        REQUIRE(td->last_td_id == 1001);
        REQUIRE(strat->results.empty());
    }

    auto td = make_shared<recovery_td_t>();
    td->session = "20261209/1/8";
    auto ts = trade_server_t::new_trade_server(td);
    REQUIRE(ts->open_journal(path));
    auto strat = make_shared<named_strategy_t>("rb_strat");
    auto claimed = claim(ts, strat, "rb1705");

    query_placeorder_t orders;
    orders.set_succeed(true);
    auto* row = orders.add_info();
    row->set_local_id(1001);
    row->set_contract("rb1705");
    row->set_exchange_id("      E300");
    row->set_target_px(3500.0);
    row->set_target_vo(3);
    row->set_filled_volume(1);
    row->set_cancel_volume(0);
    row->set_remain_volume(2);
    row->set_avg_filled_px(3500.0);
    row->set_done(false);
    row->set_broker_session("20261209/1/7");
    finish_startup(ts, orders);

    REQUIRE(claimed->called);
    REQUIRE(claimed->state.volume == 1);
    REQUIRE(claimed->state.live_orders.size() == 1);
    REQUIRE(claimed->state.live_orders[0].ts_id == old_id);
    REQUIRE(claimed->state.live_orders[0].remain == 2);
    ts.reset();
    std::remove(path.c_str());
}

TEST_CASE("restart adopts a live order and hands it back to its strategy", "[trade][journal][recovery]")
{
    config_t::init_conf();
    const auto path = temp_journal_path("adopt");
    uint64_t old_id = 0;

    // 第一次运行：下 GFD 买单 5 手，成交 2 手后进程退出
    {
        auto td = make_shared<recovery_td_t>();
        auto ts = trade_server_t::new_trade_server(td);
        REQUIRE(ts->open_journal(path));
        finish_startup(ts, query_placeorder_t());

        auto strat = make_shared<named_strategy_t>("rb_strat");
        auto order = make_gfd_order("rb1705", 5, 3500.0);
        msg_t request = {msg_t::PLC_ORD, &order};
        ts->send(request, strat);
        ts->wait_idle();
        REQUIRE(strat->results.size() >= 1);
        REQUIRE(strat->results.back().status() == order_result_t::ACCEPT);
        old_id = strat->results.back().local_id();

        order_result_t partial;
        partial.set_local_id(td->last_td_id);
        partial.set_contract("rb1705");
        partial.set_exchange_id("      E100");
        partial.set_status(order_result_t::PARTIAL);
        partial.set_done(false);
        partial.set_direction(place_order_t::OPEN);
        partial.set_time_condition(place_order_t::GFD);
        partial.set_target_px(3500.0);
        partial.set_target_vo(5);
        partial.set_price(3500.0);
        partial.set_filled_volume(2);
        partial.set_cancel_volume(0);
        partial.set_remain_volume(3);
        partial.set_avg_filled_px(3500.0);
        partial.set_broker_session(td->session);
        td->report(partial);
        ts->wait_idle();
        REQUIRE(strat->results.back().status() == order_result_t::PARTIAL);
    }

    // 第二次运行：策略先来认领，挂单快照到达后才回调
    auto td = make_shared<recovery_td_t>();
    td->session = "20261209/1/8";
    auto ts = trade_server_t::new_trade_server(td);
    REQUIRE(ts->open_journal(path));
    auto strat = make_shared<named_strategy_t>("rb_strat");
    auto other = make_shared<named_strategy_t>("other_strat");
    auto claimed = claim(ts, strat, "rb1705");
    auto claimed_other = claim(ts, other, "rb1705");
    ts->wait_idle();
    REQUIRE_FALSE(claimed->called);

    // 离线期间又成交 1 手
    query_placeorder_t orders;
    orders.set_succeed(true);
    auto* row = orders.add_info();
    row->set_local_id(1001);
    row->set_contract("rb1705");
    row->set_exchange_id("      E100");
    row->set_target_px(3500.0);
    row->set_target_vo(5);
    row->set_filled_volume(3);
    row->set_cancel_volume(0);
    row->set_remain_volume(2);
    row->set_avg_filled_px(3500.0);
    row->set_done(false);
    row->set_broker_session("20261209/1/7");
    finish_startup(ts, orders);

    REQUIRE(claimed->called);
    REQUIRE(claimed->state.volume == 3);
    REQUIRE(claimed->state.avg_filled_price == Approx(3500.0));
    REQUIRE(claimed->state.live_orders.size() == 1);
    REQUIRE(claimed->state.live_orders[0].ts_id == old_id);
    REQUIRE(claimed->state.live_orders[0].remain == 2);
    REQUIRE(claimed_other->called);
    REQUIRE(claimed_other->state.volume == 0);
    REQUIRE(claimed_other->state.live_orders.empty());
    REQUIRE(other->results.empty());

    REQUIRE(strat->results.size() == 1);
    REQUIRE(strat->results[0].status() == order_result_t::ACCEPT);
    REQUIRE(strat->results[0].local_id() == old_id);
    REQUIRE(strat->results[0].remain_volume() == 2);
    REQUIRE(strat->results[0].filled_volume() == 3);

    // 新单号接在旧单号之后
    auto order = make_gfd_order("rb1710", 1, 3400.0);
    msg_t request = {msg_t::PLC_ORD, &order};
    ts->send(request, other);
    ts->wait_idle();
    REQUIRE(other->results.back().status() == order_result_t::ACCEPT);
    REQUIRE(other->results.back().local_id() > old_id);

    // 别的策略撤不了；原策略撤单走 EXT_ABT（按交易所编号）
    cancel_order_t cancel;
    cancel.set_local_id(old_id);
    msg_t foreign = {msg_t::ABT_ORD, &cancel};
    ts->send(foreign, other);
    ts->wait_idle();
    REQUIRE(other->results.back().status() == order_result_t::REJECT);
    REQUIRE(td->ext_cancels.empty());

    msg_t own = {msg_t::ABT_ORD, &cancel};
    ts->send(own, strat);
    ts->wait_idle();
    REQUIRE(td->ext_cancels.size() == 1);
    REQUIRE(td->ext_cancels[0] == "      E100");
    REQUIRE(td->ext_cancel_local_ids[0] == 0);   // 旧会话的 OrderRef 不带过去
    REQUIRE(td->cancels == 0);

    // 柜台拒绝撤单：原策略收到 CANCEL_REJECTED，可以再撤
    order_result_t rejected;
    rejected.set_exchange_id("      E100");
    rejected.set_status(order_result_t::CANCEL_REJECTED);
    rejected.set_done(false);
    REQUIRE(td->ext_cancel_receptor);
    td->ext_cancel_receptor->recv(msg_t{msg_t::ORD_STS, &rejected});
    ts->wait_idle();
    REQUIRE(strat->results.size() == 2);
    REQUIRE(strat->results[1].status() == order_result_t::CANCEL_REJECTED);
    REQUIRE(strat->results[1].local_id() == old_id);
    REQUIRE(strat->results[1].remain_volume() == 2);
    strat->results.pop_back();

    // 同一接收方收到的外部委托回报（无状态）不当作撤单拒绝
    order_result_t working;
    working.set_exchange_id("      E100");
    td->ext_cancel_receptor->recv(msg_t{msg_t::ORD_STS, &working});
    ts->wait_idle();
    REQUIRE(strat->results.size() == 1);

    ts->send(own, strat);
    ts->wait_idle();
    REQUIRE(td->ext_cancels.size() == 2);

    // 柜台推来的外部回报：再成交 1 手后撤单完结，路由给原策略
    order_result_t ext;
    ext.set_local_id(1001);
    ext.set_contract("rb1705");
    ext.set_exchange_id("      E100");
    ext.set_target_px(3500.0);
    ext.set_target_vo(5);
    ext.set_filled_volume(4);
    ext.set_cancel_volume(1);
    ext.set_remain_volume(0);
    ext.set_avg_filled_px(3500.0);
    ext.set_done(true);
    ext.set_broker_session("20261209/1/7");
    td->push_external(ext);
    ts->wait_idle();
    REQUIRE(strat->results.size() == 2);
    REQUIRE(strat->results[1].local_id() == old_id);
    REQUIRE(strat->results[1].status() == order_result_t::CANCEL);
    REQUIRE(strat->results[1].done());
    REQUIRE(strat->results[1].volume() == 1);
    REQUIRE(strat->results[1].cancel() == 1);

    // 完结后再推同一笔只当外部委托，不再路由
    td->push_external(ext);
    ts->wait_idle();
    REQUIRE(strat->results.size() == 2);
    ts.reset();

    // 第三次运行：认领返回当日持仓 4 手
    auto td3 = make_shared<recovery_td_t>();
    auto ts3 = trade_server_t::new_trade_server(td3);
    REQUIRE(ts3->open_journal(path));
    auto strat3 = make_shared<named_strategy_t>("rb_strat");
    auto claimed3 = claim(ts3, strat3, "rb1705");
    ts3->wait_idle();
    REQUIRE_FALSE(claimed3->called);   // rb1710 那笔还没完结，要等挂单快照核对
    query_placeorder_t none;
    none.set_succeed(true);
    finish_startup(ts3, none);
    REQUIRE(claimed3->called);
    REQUIRE(claimed3->state.volume == 4);
    REQUIRE(claimed3->state.live_orders.empty());
    ts3.reset();
    std::remove(path.c_str());
}

TEST_CASE("restart marks journal orders missing at the counter as done", "[trade][journal][recovery]")
{
    config_t::init_conf();
    const auto path = temp_journal_path("missing");
    {
        order_journal_t journal;
        REQUIRE(journal.open(path));
        journal.record_place(900001, "rb_strat", make_gfd_order("rb1705", -2, 3600.0));
        journal.record_bind(900001, 1500, "20261209/1/7");
    }

    auto td = make_shared<recovery_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    REQUIRE(ts->open_journal(path));
    auto strat = make_shared<named_strategy_t>("rb_strat");
    auto claimed = claim(ts, strat, "rb1705");
    query_placeorder_t empty;
    empty.set_succeed(true);
    finish_startup(ts, empty);
    REQUIRE(claimed->called);
    REQUIRE(claimed->state.live_orders.empty());
    REQUIRE(strat->results.empty());
    ts.reset();

    order_journal_t reread;
    REQUIRE(reread.open(path));
    REQUIRE(reread.orders().at(900001).done);
    std::remove(path.c_str());
}

TEST_CASE("claim without a journal answers at once with nothing to recover", "[trade][journal][recovery]")
{
    config_t::init_conf();
    auto td = make_shared<recovery_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto strat = make_shared<named_strategy_t>("rb_strat");
    auto claimed = claim(ts, strat, "rb1705");
    ts->wait_idle();
    REQUIRE(claimed->called);
    REQUIRE(claimed->state.volume == 0);
    REQUIRE(claimed->state.live_orders.empty());
}

TEST_CASE("order handler holds new orders until it has claimed the last run", "[trade][journal][recovery]")
{
    config_t::init_conf();
    const auto path = temp_journal_path("handler");
    {
        order_journal_t journal;
        REQUIRE(journal.open(path));
        journal.record_place(800001, "oh_strat", make_gfd_order("rb1705", 4, 3500.0));
        journal.record_bind(800001, 1200, "20261209/1/9");
        order_result_t partial;
        partial.set_status(order_result_t::PARTIAL);
        partial.set_filled_volume(1);
        partial.set_cancel_volume(0);
        partial.set_remain_volume(3);
        partial.set_done(false);
        partial.set_avg_filled_px(3500.0);
        partial.set_exchange_id("E200");
        journal.record_report(800001, partial);
    }

    auto td = make_shared<recovery_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    REQUIRE(ts->open_journal(path));
    auto pm = make_shared<ploutus::pricer::strategy::position_monitor_t>("rb1705", "fixed", 0.0, 1.0, 19.0);
    auto handler = make_shared<ploutus::pricer::strategy::order_handler_t>("rb1705", "oh_strat", 1.0, pm, ts, nullptr);
    REQUIRE(handler->order_owner_name() == "oh_strat");

    handler->subscribe();   // 无信号服务：只发起认领
    ts->wait_idle();
    REQUIRE_FALSE(handler->recovery_done());

    // 认领前的下单被丢弃，理论持仓不动
    handler->gfd_limit_order(1, 1, 3400.0);
    ts->wait_idle();
    REQUIRE(td->last_td_id == 0);
    REQUIRE(handler->get_position().theo_position == 0);

    // 离线期间又成交 1 手
    query_placeorder_t orders;
    orders.set_succeed(true);
    auto* row = orders.add_info();
    row->set_local_id(1200);
    row->set_contract("rb1705");
    row->set_exchange_id("E200");
    row->set_target_px(3500.0);
    row->set_target_vo(4);
    row->set_filled_volume(2);
    row->set_cancel_volume(0);
    row->set_remain_volume(2);
    row->set_done(false);
    row->set_broker_session("20261209/1/9");
    finish_startup(ts, orders);

    REQUIRE(handler->recovery_done());
    REQUIRE(handler->get_position().current_position == 2);
    REQUIRE(handler->get_position().theo_position == 2);   // 旧单剩余 2 手在途

    // 旧单余下 2 手成交：持仓 4 手，在途清零
    order_result_t ext;
    ext.set_local_id(1200);
    ext.set_contract("rb1705");
    ext.set_exchange_id("E200");
    ext.set_target_px(3500.0);
    ext.set_target_vo(4);
    ext.set_filled_volume(4);
    ext.set_cancel_volume(0);
    ext.set_remain_volume(0);
    ext.set_avg_filled_px(3500.0);
    ext.set_done(true);
    td->push_external(ext);
    ts->wait_idle();
    REQUIRE(handler->get_position().current_position == 4);
    REQUIRE(handler->get_position().theo_position == 0);

    // 认领完成后正常下单
    handler->gfd_limit_order(2, -1, 3600.0);
    ts->wait_idle();
    REQUIRE(td->last_td_id != 0);
    REQUIRE(handler->get_position().theo_position == -1);

    ts.reset();
    std::remove(path.c_str());
}

// 接管的已部分成交旧单：认领时 Ts 先补一条 ACCEPT，order_handler 据此登记，stop 时 cancel_all_orders 能撤掉它
TEST_CASE("order handler can cancel a partially filled order taken over from the last run", "[trade][journal][recovery]")
{
    config_t::init_conf();
    const auto path = temp_journal_path("handler_cancel");
    {
        order_journal_t journal;
        REQUIRE(journal.open(path));
        journal.record_place(800101, "oh_cancel", make_gfd_order("rb1705", 4, 3500.0));
        journal.record_bind(800101, 1300, "20261209/1/9");
    }

    auto td = make_shared<recovery_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    REQUIRE(ts->open_journal(path));
    auto pm = make_shared<ploutus::pricer::strategy::position_monitor_t>("rb1705", "fixed", 0.0, 1.0, 19.0);
    auto handler = make_shared<ploutus::pricer::strategy::order_handler_t>("rb1705", "oh_cancel", 1.0, pm, ts, nullptr);
    handler->subscribe();
    ts->wait_idle();

    query_placeorder_t orders;
    orders.set_succeed(true);
    auto* row = orders.add_info();
    row->set_local_id(1300);
    row->set_contract("rb1705");
    row->set_exchange_id("E300");
    row->set_target_px(3500.0);
    row->set_target_vo(4);
    row->set_filled_volume(1);
    row->set_cancel_volume(0);
    row->set_remain_volume(3);
    row->set_done(false);
    row->set_broker_session("20261209/1/9");
    finish_startup(ts, orders);
    REQUIRE(handler->recovery_done());
    REQUIRE(handler->has_bid());

    const auto cancels_before = td->cancels + td->ext_cancels.size();
    handler->cancel_all_orders();
    ts->wait_idle();
    REQUIRE(td->cancels + td->ext_cancels.size() == cancels_before + 1);

    ts.reset();
    std::remove(path.c_str());
}

// 接管旧单撤单走 EXT_ABT：柜台拒撤的 CANCEL_REJECTED 经 Ts 回到 order_handler，清掉撤单中标记，策略能再撤；
// 连续两次拒撤也一样。最后柜台推来撤单完结，挂单表、实际持仓和理论持仓都按它结清
TEST_CASE("order handler retries the cancel of a taken-over order after each cancel rejection", "[trade][journal][recovery]")
{
    config_t::init_conf();
    const auto path = temp_journal_path("handler_cancel_rejected");
    {
        order_journal_t journal;
        REQUIRE(journal.open(path));
        journal.record_place(800201, "oh_reject", make_gfd_order("rb1705", 4, 3500.0));
        journal.record_bind(800201, 1400, "20261209/1/9");
    }

    auto td = make_shared<recovery_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    REQUIRE(ts->open_journal(path));
    auto pm = make_shared<ploutus::pricer::strategy::position_monitor_t>("rb1705", "fixed", 0.0, 1.0, 19.0);
    auto handler = make_shared<ploutus::pricer::strategy::order_handler_t>("rb1705", "oh_reject", 1.0, pm, ts, nullptr);
    handler->subscribe();
    ts->wait_idle();

    query_placeorder_t orders;
    orders.set_succeed(true);
    auto* row = orders.add_info();
    row->set_local_id(1400);
    row->set_contract("rb1705");
    row->set_exchange_id("E400");
    row->set_target_px(3500.0);
    row->set_target_vo(4);
    row->set_filled_volume(1);
    row->set_cancel_volume(0);
    row->set_remain_volume(3);
    row->set_done(false);
    row->set_broker_session("20261209/1/9");
    finish_startup(ts, orders);
    REQUIRE(handler->recovery_done());
    REQUIRE(handler->has_bid());
    REQUIRE(handler->get_position().current_position == 1);
    REQUIRE(handler->get_position().theo_position == 3);

    // 柜台拒撤：和 CTP Td 一样只带交易所编号、状态和时间戳
    const auto reject_cancel = [&td, &ts](const uint64_t timestamp)
    {
        order_result_t rejected;
        rejected.set_exchange_id("E400");
        rejected.set_status(order_result_t::CANCEL_REJECTED);
        rejected.set_done(false);
        rejected.set_timestamp(timestamp);
        REQUIRE(td->ext_cancel_receptor);
        td->ext_cancel_receptor->recv(msg_t{msg_t::ORD_STS, &rejected});
        ts->wait_idle();
    };

    handler->cancel_all_orders();
    ts->wait_idle();
    REQUIRE(td->ext_cancels.size() == 1);
    handler->cancel_all_orders();   // 撤单中：不重复发
    ts->wait_idle();
    REQUIRE(td->ext_cancels.size() == 1);

    reject_cancel(1001);
    REQUIRE(handler->has_bid());
    handler->cancel_all_orders();
    ts->wait_idle();
    REQUIRE(td->ext_cancels.size() == 2);

    reject_cancel(1002);
    REQUIRE(handler->has_bid());
    handler->cancel_all_orders();
    ts->wait_idle();
    REQUIRE(td->ext_cancels.size() == 3);

    // 撤单生效前又成交 1 手，余下 2 手撤掉
    order_result_t done;
    done.set_local_id(1400);
    done.set_contract("rb1705");
    done.set_exchange_id("E400");
    done.set_target_px(3500.0);
    done.set_target_vo(4);
    done.set_filled_volume(2);
    done.set_cancel_volume(2);
    done.set_remain_volume(0);
    done.set_avg_filled_px(3500.0);
    done.set_done(true);
    td->push_external(done);
    ts->wait_idle();
    REQUIRE_FALSE(handler->has_bid());
    REQUIRE(handler->get_position().current_position == 2);
    REQUIRE(handler->get_position().theo_position == 0);

    // 完结后的拒撤（迟到）不再路由
    reject_cancel(1003);
    REQUIRE(td->ext_cancels.size() == 3);

    ts.reset();
    std::remove(path.c_str());
}

TEST_CASE("regression strategy claims its orders from the last run when created", "[trade][journal][recovery]")
{
    config_t::init_conf();
    const auto path = temp_journal_path("regression");
    {
        order_journal_t journal;
        REQUIRE(journal.open(path));
        journal.record_place(700001, "regression.smoke", make_gfd_order("rb1705", 1, 3196.0));
        journal.record_bind(700001, 1300, "20261209/1/10");
        order_result_t accepted;
        accepted.set_status(order_result_t::ACCEPT);
        accepted.set_filled_volume(0);
        accepted.set_cancel_volume(0);
        accepted.set_remain_volume(1);
        accepted.set_done(false);
        accepted.set_exchange_id("E300");
        journal.record_report(700001, accepted);
    }

    auto td = make_shared<recovery_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    REQUIRE(ts->open_journal(path));
    auto ss = make_shared<regression_test::regression_ss_fake_t>();
    auto strategy = ploutus::pricer::strategy::regression_t::new_strategy("regression.smoke", "20161111", ts, ss);
    ts->wait_idle();
    REQUIRE_FALSE(ts->has_receptor_for_test(700001));

    query_placeorder_t orders;
    orders.set_succeed(true);
    auto* row = orders.add_info();
    row->set_local_id(1300);
    row->set_contract("rb1705");
    row->set_exchange_id("E300");
    row->set_target_px(3196.0);
    row->set_target_vo(1);
    row->set_filled_volume(0);
    row->set_cancel_volume(0);
    row->set_remain_volume(1);
    row->set_done(false);
    row->set_broker_session("20261209/1/10");
    finish_startup(ts, orders);

    // 创建策略即发起认领：旧单的回报改由该策略接收
    REQUIRE(ts->has_receptor_for_test(700001));

    strategy.reset();
    ts.reset();
    std::remove(path.c_str());
}

// regression_t 整条链：认领旧单 → stop 撤单（order_handler → Ts → EXT_ABT）→ 柜台两次拒撤后策略仍能再撤
// → 柜台推来撤单完结（外部委托回报 → Ts → order_handler → regression_t），旧单的回报路由随之撤掉
TEST_CASE("regression strategy cancels a taken-over order through the whole order chain", "[trade][journal][recovery]")
{
    config_t::init_conf();
    const auto path = temp_journal_path("regression_cancel");
    {
        order_journal_t journal;
        REQUIRE(journal.open(path));
        journal.record_place(700101, "regression.smoke", make_gfd_order("rb1705", 2, 3196.0));
        journal.record_bind(700101, 1500, "20261209/1/10");
    }

    auto td = make_shared<recovery_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    REQUIRE(ts->open_journal(path));
    auto ss = make_shared<regression_test::regression_ss_fake_t>();
    auto strategy = ploutus::pricer::strategy::regression_t::new_strategy("regression.smoke", "20161111", ts, ss);

    query_placeorder_t orders;
    orders.set_succeed(true);
    auto* row = orders.add_info();
    row->set_local_id(1500);
    row->set_contract("rb1705");
    row->set_exchange_id("E500");
    row->set_target_px(3196.0);
    row->set_target_vo(2);
    row->set_filled_volume(0);
    row->set_cancel_volume(0);
    row->set_remain_volume(2);
    row->set_done(false);
    row->set_broker_session("20261209/1/10");
    finish_startup(ts, orders);
    REQUIRE(ts->has_receptor_for_test(700101));

    const auto reject_cancel = [&td, &ts](const uint64_t timestamp)
    {
        order_result_t rejected;
        rejected.set_exchange_id("E500");
        rejected.set_status(order_result_t::CANCEL_REJECTED);
        rejected.set_done(false);
        rejected.set_timestamp(timestamp);
        REQUIRE(td->ext_cancel_receptor);
        td->ext_cancel_receptor->recv(msg_t{msg_t::ORD_STS, &rejected});
        ts->wait_idle();
    };

    strategy->stop();
    ts->wait_idle();
    REQUIRE(td->ext_cancels.size() == 1);
    REQUIRE(td->ext_cancels[0] == "E500");

    reject_cancel(2001);
    strategy->stop();
    ts->wait_idle();
    REQUIRE(td->ext_cancels.size() == 2);

    reject_cancel(2002);
    strategy->stop();
    ts->wait_idle();
    REQUIRE(td->ext_cancels.size() == 3);

    order_result_t done;
    done.set_local_id(1500);
    done.set_contract("rb1705");
    done.set_exchange_id("E500");
    done.set_target_px(3196.0);
    done.set_target_vo(2);
    done.set_filled_volume(0);
    done.set_cancel_volume(2);
    done.set_remain_volume(0);
    done.set_done(true);
    td->push_external(done);
    ts->wait_idle();
    REQUIRE_FALSE(ts->has_receptor_for_test(700101));

    // 已完结：再 stop 不会再撤
    strategy->stop();
    ts->wait_idle();
    REQUIRE(td->ext_cancels.size() == 3);

    strategy.reset();
    ts.reset();
    std::remove(path.c_str());
}
