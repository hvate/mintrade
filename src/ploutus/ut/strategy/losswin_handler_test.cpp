/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Zyan Wu
 */

#include "../../pricer/strategy/losswin_handler_t.h"
#include "../../pricer/strategy/order_handler_t.h"
#include "../../signal/market_data_t.h"
#include "../../protobuf/msg_t.h"
#include "td_fake.h"
#include "../md_fake.h"
#include <protobuf/order_t.pb.h>
#include <google/protobuf/text_format.h>
#include <catch.hpp>
#include <memory>
#include <queue>
#include <iostream>

using namespace ploutus::pricer::strategy;
using namespace ploutus::i;
using namespace ploutus::signal;
using namespace ploutus::protobuf;
using namespace std;
using fake_td_t = strategy::fake::td_exchange_t;
using fake_md_t = fake::md_exchange_t;

namespace
{
    class rejecter_t: public fake_td_t
    {
        public:
            rejecter_t(): fake_td_t{false}
            {
            }
            void send(msg_t & msg, shared_ptr<receptor_i> receptor)
            {
                if (reject_next_ && msg.type == msg_t::PLC_ORD)
                {
                    order_result_t result;
                    result.set_done(true);
                    result.set_reason(order_result_t::SELF_TRADE);
                    msg_t rsp = { msg_t::ORD_STS, &result };
                    receptor->recv(rsp);
                    reject_next_ = false;
                    return;
                }
                fake_td_t::send(msg, receptor);
            }
            void reject_next()
            {
                reject_next_ = true;
            }
        private:
            bool reject_next_ = false;
    };
    class test_t: public receptor_i
    {
        public:
            virtual void recv(const ploutus::protobuf::msg_t & msg) override
            {
                if (msg.type == msg_t::ORD_STS)
                {
                    results_.push(*static_cast<const order_result_t *>(msg.buf));
                }
            }

            bool dequeue(order_result_t & result)
            {
                if (results_.size())
                {
                    result = results_.front();
                    results_.pop();
                    return true;
                }
                return false;
            }
        private:
            queue<order_result_t> results_;
    };
    template <typename T>
    void _print(const T & result)
    {
        string s;
        google::protobuf::TextFormat::PrintToString(result, &s);
        cout<<s<<endl;
    }
}


TEST_CASE("losswin handler test", "[losswin]")
{
    auto td = make_shared<fake_td_t>(false);
    auto fake_md = make_shared<fake_md_t>();
    shared_ptr<position_monitor_t> pm(new position_monitor_t("c", "fixed", 0.02, 2, 3));
    auto poh = make_shared<order_handler_t>(
            "c",
            "c log",
            2,
            pm,
            td,
            fake_md);
    auto losswin = make_shared<losswin_handler_t>(poh, 2);
    auto test = make_shared<test_t>();
    poh->set_chain(losswin, false);
    losswin->set_chain(test);

    ploutus::signal::market_data_t md;
    msg_t msg{msg_t::ACK_MKT, &md};
    losswin->recv(msg);
    md.bid[0].volume = md.ask[0].volume = 1;
    md.bid[0].price = md.ask[0].price = 5;
    msg.type = msg_t::PUB_MKT;
    losswin->recv(msg);
    place_order_t place;
    order_result_t result;
    cancel_order_t abort;

    SECTION("place order")
    {
        // simple cancel
        auto id = losswin->place_limit_order(0, 10, 10, 20, 5);
        REQUIRE(td->dequeue(place));
        REQUIRE(place.price() == 10);
        REQUIRE(place.volume() == 10);
        REQUIRE(place.time_condition() == place_order_t::GFD);
        REQUIRE(!test->dequeue(result));
        td->on_order(id, order_result_t::ACCEPT, 0, 0, 0, false);
        REQUIRE(!test->dequeue(result));

        losswin->stop_order(id);
        REQUIRE(td->dequeue(abort));
        REQUIRE(abort.local_id() == id);
        td->on_order(id, order_result_t::CANCEL, 0, 0, 0, true);
        REQUIRE(test->dequeue(result));
        REQUIRE(result.status() == order_result_t::CANCEL);

        // simple reject
        id = losswin->place_limit_order(0, 10, 10, 20, 5);
        REQUIRE(td->dequeue(place));
        td->on_order(id, order_result_t::REJECT, 0, 0, 0, true);
        REQUIRE(test->dequeue(result));
        REQUIRE(result.status() == order_result_t::REJECT);
        REQUIRE(result.local_id() == id);

        // simple profit success
        id = losswin->place_limit_order(0, 10, 10, 20, 5);
        REQUIRE(td->dequeue(place));
        td->on_order(id, order_result_t::ACCEPT, 0, 0, 0, false);
        td->on_order(id, order_result_t::PARTIAL, 5, false);
        REQUIRE(test->dequeue(result));
        REQUIRE(result.status() == order_result_t::PARTIAL);
        REQUIRE(result.local_id() == id);
        REQUIRE(!result.done());
        REQUIRE(td->dequeue(place));
        REQUIRE(place.price() == 20);
        REQUIRE(place.volume() == -5);
        REQUIRE(place.time_condition() == place_order_t::GFD);
        td->on_order(id, order_result_t::PARTIAL, 8, true);
        REQUIRE(test->dequeue(result));
        REQUIRE(result.done());
        REQUIRE(result.status() == order_result_t::PARTIAL);
        REQUIRE(td->dequeue(place));
        REQUIRE(place.price() == 20);
        REQUIRE(place.volume() == -3);
        td->on_order(id + 1, order_result_t::ACCEPT, 0, false);
        td->on_order(id + 2, order_result_t::ACCEPT, 0, false);
        td->on_order(id + 1, order_result_t::FILLED, -5, true);
        td->on_order(id + 2, order_result_t::FILLED, -3, true);

        losswin->stop_order(id);
        REQUIRE(!test->dequeue(result));
        REQUIRE(!td->dequeue(place));
        REQUIRE(!td->dequeue(abort));

        // simple profit partial done stopped.
        SECTION("simple profit terminate")
        {
            id = losswin->place_limit_order(0, 10, 10, 20, 5);
            REQUIRE(td->dequeue(place));
            td->on_order(id + 2, order_result_t::ACCEPT, 0, false);
            td->on_order(id + 2, order_result_t::PARTIAL, 5, false);

            REQUIRE(test->dequeue(result));
            REQUIRE(result.status() == order_result_t::PARTIAL);
            REQUIRE(result.local_id() == id);
            REQUIRE(!result.done());
            REQUIRE(td->dequeue(place));
            REQUIRE(place.price() == 20);
            REQUIRE(place.volume() == -5);
            REQUIRE(place.time_condition() == place_order_t::GFD);

            td->on_order(id + 3, order_result_t::ACCEPT, 0, false);
            losswin->terminate(5);

            REQUIRE(td->dequeue(abort));
            REQUIRE(abort.local_id() == id + 2);
            REQUIRE(td->dequeue(abort));
            REQUIRE(abort.local_id() == id + 3);

            td->on_order(id + 2, order_result_t::PARTIAL, 5, true);
            REQUIRE(test->dequeue(result));
            td->on_order(id + 3, order_result_t::CANCEL, 0, true);

            md.bid[0].price = 4.5;
            md.ask[0].price = 5.5;
            losswin->recv(msg);

            REQUIRE(!test->dequeue(result));
            REQUIRE(!td->dequeue(abort));
            REQUIRE(td->dequeue(place));
            REQUIRE(place.volume() == -1);
            REQUIRE(place.price() == 4.5);
            REQUIRE(place.time_condition() == place_order_t::IOC);

            losswin->recv(msg);

            REQUIRE(!test->dequeue(result));
            REQUIRE(!td->dequeue(abort));
            REQUIRE(td->dequeue(place));
            REQUIRE(place.volume() == -1);
            REQUIRE(place.price() == 4.5);
            REQUIRE(place.time_condition() == place_order_t::IOC);

            losswin->recv(msg);

            REQUIRE(!test->dequeue(result));
            REQUIRE(!td->dequeue(abort));
            REQUIRE(td->dequeue(place));
            REQUIRE(place.volume() == -1);
            REQUIRE(place.price() == 4.5);
            REQUIRE(place.time_condition() == place_order_t::IOC);

            td->on_order(id + 4, order_result_t::ACCEPT, 0, false);
            td->on_order(id + 4, order_result_t::CANCEL, 0, -1, 0,  true);
            td->on_order(id + 5, order_result_t::ACCEPT, 0, false);
            td->on_order(id + 5, order_result_t::CANCEL, 0, -1, 0, true);
            td->on_order(id + 6, order_result_t::ACCEPT, 0, false);
            td->on_order(id + 6, order_result_t::CANCEL, 0, -1, 0, true);

            losswin->recv(msg);

            REQUIRE(!test->dequeue(result));
            REQUIRE(!td->dequeue(abort));
            REQUIRE(td->dequeue(place));
            REQUIRE(place.volume() == -2);
            REQUIRE(place.price() == 4.5);
            REQUIRE(place.time_condition() == place_order_t::IOC);

            losswin->recv(msg);

            REQUIRE(!test->dequeue(result));
            REQUIRE(!td->dequeue(abort));
            REQUIRE(td->dequeue(place));
            REQUIRE(place.volume() == -3);
            REQUIRE(place.price() == 0.5);
            REQUIRE(place.time_condition() == place_order_t::IOC);

            losswin->recv(msg);
            REQUIRE(!test->dequeue(result));
            REQUIRE(!td->dequeue(abort));
            REQUIRE(!td->dequeue(place));
        }
        SECTION("simple profit partial done")
        {
            id = losswin->place_limit_order(0, 10, 10, 20, 5);
            REQUIRE(td->dequeue(place));
            td->on_order(id + 2, order_result_t::ACCEPT, 0, false);
            td->on_order(id + 2, order_result_t::PARTIAL, 5, false);

            REQUIRE(test->dequeue(result));
            REQUIRE(result.status() == order_result_t::PARTIAL);
            REQUIRE(result.local_id() == id);
            REQUIRE(!result.done());
            REQUIRE(td->dequeue(place));
            REQUIRE(place.price() == 20);
            REQUIRE(place.volume() == -5);
            REQUIRE(place.time_condition() == place_order_t::GFD);

            td->on_order(id + 3, order_result_t::ACCEPT, 0, false);
            td->on_order(id + 3, order_result_t::PARTIAL, -3, false);
            REQUIRE(!test->dequeue(result));
            REQUIRE(!td->dequeue(place));
            REQUIRE(!td->dequeue(abort));

            md.bid[0].price = 5;
            md.ask[0].price = 7;

            losswin->recv(msg);
            REQUIRE(!test->dequeue(result));
            REQUIRE(!td->dequeue(place));
            REQUIRE(!td->dequeue(abort));
            md.bid[0].price = 4.5;
            md.ask[0].price = 5.5;

            losswin->recv(msg);
            REQUIRE(td->dequeue(abort));
            REQUIRE(abort.local_id() == id + 2);
            REQUIRE(td->dequeue(abort));
            REQUIRE(abort.local_id() == id + 3);

            td->on_order(id + 2, order_result_t::PARTIAL, 5, true);
            REQUIRE(test->dequeue(result));
            REQUIRE(result.local_id() == id);
            REQUIRE(!td->dequeue(place));
            REQUIRE(!td->dequeue(abort));
            td->on_order(id + 3, order_result_t::PARTIAL, -3, true);
            losswin->recv(msg);
            REQUIRE(!test->dequeue(result));
            REQUIRE(!td->dequeue(abort));
            REQUIRE(td->dequeue(place));
            REQUIRE(place.price() == .5);
            REQUIRE(place.volume() == -2);
            REQUIRE(place.time_condition() == place_order_t::IOC);
            td->on_order(id + 4, order_result_t::ACCEPT, 0, false);
            td->on_order(id + 4, order_result_t::PARTIAL, -1, true);
            losswin->recv(msg);
            REQUIRE(!test->dequeue(result));
            REQUIRE(!td->dequeue(abort));
            REQUIRE(td->dequeue(place));
            REQUIRE(place.price() == .5);
            REQUIRE(place.volume() == -1);
            REQUIRE(place.time_condition() == place_order_t::IOC);
            td->on_order(id + 5, order_result_t::ACCEPT, 0, false);
            td->on_order(id + 5, order_result_t::FILLED, -1, true);
        }
    }
    SECTION("place win order")
    {
        auto id = losswin->place_win_order(0, 10, 10, 20, 5);
        REQUIRE(td->dequeue(place));
        REQUIRE(!test->dequeue(result));
        REQUIRE(!td->dequeue(place));
        REQUIRE(place.price() == 20);
        REQUIRE(place.volume() == -10);
        REQUIRE(place.time_condition() == place_order_t::GFD);
        td->on_order(id, order_result_t::ACCEPT, 0, false);
        td->on_order(id, order_result_t::FILLED, -10, true);
        REQUIRE(!test->dequeue(result));
        losswin->stop_order(id);
        REQUIRE(!test->dequeue(result));
        REQUIRE(!td->dequeue(abort));
        REQUIRE(!td->dequeue(place));
    }
    SECTION("place loss order")
    {
        auto id = losswin->place_loss_order(0, 10, 10, 5);
        REQUIRE(td->dequeue(place));
        REQUIRE(!test->dequeue(result));
        REQUIRE(!td->dequeue(place));
        REQUIRE(place.price() == 1);
        REQUIRE(place.volume() == -10);
        REQUIRE(place.time_condition() == place_order_t::IOC);
        td->on_order(id, order_result_t::ACCEPT, 0, false);
        td->on_order(id, order_result_t::PARTIAL, -6, true);
        losswin->recv(msg);
        REQUIRE(td->dequeue(place));
        REQUIRE(!test->dequeue(result));
        REQUIRE(!td->dequeue(place));
        REQUIRE(place.price() == 1);
        REQUIRE(place.volume() == -4);
        REQUIRE(place.time_condition() == place_order_t::IOC);
        td->on_order(id + 1, order_result_t::ACCEPT, 0, false);
        td->on_order(id + 1, order_result_t::FILLED, -1, true);
    }
}

TEST_CASE("losswin handler test reject once", "[losswin_r]")
{
    auto td = make_shared<rejecter_t>();
    auto fake_md = make_shared<fake_md_t>();
    shared_ptr<position_monitor_t> pm(new position_monitor_t("c", "fixed", 0.02, 2, 3));
    auto poh = make_shared<order_handler_t>(
            "c",
            "c log",
            2,
            pm, 
            td,
            fake_md);
    auto losswin = make_shared<losswin_handler_t>(poh, 2);
    auto test = make_shared<test_t>();
    poh->set_chain(losswin, false);
    losswin->set_chain(test);

    ploutus::signal::market_data_t md;
    msg_t msg{msg_t::ACK_MKT, &md};
    losswin->recv(msg);
    md.bid[0].volume = md.ask[0].volume = 1;
    md.bid[0].price = md.ask[0].price = 5;
    msg.type = msg_t::PUB_MKT;
    losswin->recv(msg);
    place_order_t place;
    order_result_t result;
    cancel_order_t abort;

    SECTION("place order & cancle by stop price")
    {
        // simple cancel
        td->reject_next();
        auto id = losswin->place_limit_order(0, 10, 10, 20, 5);
        REQUIRE(!td->dequeue(place));
        losswin->recv(msg);
        REQUIRE(!td->dequeue(place));
    }

    SECTION("place order & cancle by stop price")
    {
        td->reject_next();
        auto id = losswin->place_limit_order(0, 10, 10, 20, 5);
        REQUIRE(!td->dequeue(place));
        md.bid[0].volume = md.ask[0].volume = 1;
        md.bid[0].price = md.ask[0].price = 10;
        losswin->recv(msg);
        REQUIRE(td->dequeue(place));
        REQUIRE(place.price() == 10);
        REQUIRE(place.volume() == 10);
        REQUIRE(place.time_condition() == place_order_t::GFD);
        REQUIRE(!test->dequeue(result));
        td->on_order(id, order_result_t::ACCEPT, 0, 0, 0, false);
        REQUIRE(!test->dequeue(result));

        losswin->stop_order(id);
        REQUIRE(td->dequeue(abort));
        REQUIRE(abort.local_id() == id);
        td->on_order(id, order_result_t::CANCEL, 0, 0, 0, true);
        REQUIRE(test->dequeue(result));
        REQUIRE(result.status() == order_result_t::CANCEL);

        // simple reject
        id = losswin->place_limit_order(0, 10, 10, 20, 5);
        REQUIRE(td->dequeue(place));
        td->on_order(id, order_result_t::REJECT, 0, 0, 0, true);
        REQUIRE(test->dequeue(result));
        REQUIRE(result.status() == order_result_t::REJECT);
        REQUIRE(result.local_id() == id);

        // simple profit success
        id = losswin->place_limit_order(0, 10, 10, 20, 5);
        REQUIRE(td->dequeue(place));
        td->on_order(id, order_result_t::ACCEPT, 0, 0, 0, false);
        td->reject_next();
        td->on_order(id, order_result_t::PARTIAL, 5, false);
        REQUIRE(test->dequeue(result));
        REQUIRE(result.status() == order_result_t::PARTIAL);
        REQUIRE(result.local_id() == id);
        REQUIRE(!result.done());
        REQUIRE(!td->dequeue(place));
        losswin->recv(msg);
        REQUIRE(td->dequeue(place));
        REQUIRE(place.price() == 20);
        REQUIRE(place.volume() == -5);
        REQUIRE(place.time_condition() == place_order_t::GFD);
        td->on_order(id, order_result_t::PARTIAL, 8, true);
        REQUIRE(test->dequeue(result));
        REQUIRE(result.done());
        REQUIRE(result.status() == order_result_t::PARTIAL);
        REQUIRE(td->dequeue(place));
        REQUIRE(place.price() == 20);
        REQUIRE(place.volume() == -3);
        td->on_order(id + 1, order_result_t::ACCEPT, 0, false);
        td->on_order(id + 2, order_result_t::ACCEPT, 0, false);
        td->on_order(id + 1, order_result_t::FILLED, -5, true);
        td->on_order(id + 2, order_result_t::FILLED, -3, true);

        losswin->stop_order(id);
        REQUIRE(!test->dequeue(result));
        REQUIRE(!td->dequeue(place));
        REQUIRE(!td->dequeue(abort));

        // simple profit partial done stopped.
        id = losswin->place_limit_order(0, 10, 10, 20, 5);
        REQUIRE(td->dequeue(place));
        td->on_order(id + 2, order_result_t::ACCEPT, 0, false);
        td->on_order(id + 2, order_result_t::PARTIAL, 5, false);

        REQUIRE(test->dequeue(result));
        REQUIRE(result.status() == order_result_t::PARTIAL);
        REQUIRE(result.local_id() == id);
        REQUIRE(!result.done());
        REQUIRE(td->dequeue(place));
        REQUIRE(place.price() == 20);
        REQUIRE(place.volume() == -5);
        REQUIRE(place.time_condition() == place_order_t::GFD);

        td->on_order(id + 3, order_result_t::ACCEPT, 0, false);
        td->on_order(id + 3, order_result_t::PARTIAL, -3, false);
        REQUIRE(!test->dequeue(result));
        REQUIRE(!td->dequeue(place));
        REQUIRE(!td->dequeue(abort));

        md.bid[0].price = 5;
        md.ask[0].price = 7;

        losswin->recv(msg);
        REQUIRE(!test->dequeue(result));
        REQUIRE(!td->dequeue(place));
        REQUIRE(!td->dequeue(abort));
        md.bid[0].price = 4.5;
        md.ask[0].price = 5.5;

        losswin->recv(msg);
        REQUIRE(td->dequeue(abort));
        REQUIRE(abort.local_id() == id + 2);
        REQUIRE(td->dequeue(abort));
        REQUIRE(abort.local_id() == id + 3);

        td->on_order(id + 2, order_result_t::PARTIAL, 5, true);
        REQUIRE(test->dequeue(result));
        REQUIRE(result.local_id() == id);
        REQUIRE(!td->dequeue(place));
        REQUIRE(!td->dequeue(abort));
        td->on_order(id + 3, order_result_t::PARTIAL, -3, true);
        losswin->recv(msg);
        REQUIRE(!test->dequeue(result));
        REQUIRE(!td->dequeue(abort));
        REQUIRE(td->dequeue(place));
        REQUIRE(place.price() == .5);
        REQUIRE(place.volume() == -2);
        REQUIRE(place.time_condition() == place_order_t::IOC);
        td->on_order(id + 4, order_result_t::ACCEPT, 0, false);
        td->on_order(id + 4, order_result_t::PARTIAL, -1, true);
        losswin->recv(msg);
        REQUIRE(!test->dequeue(result));
        REQUIRE(!td->dequeue(abort));
        REQUIRE(td->dequeue(place));
        REQUIRE(place.price() == .5);
        REQUIRE(place.volume() == -1);
        REQUIRE(place.time_condition() == place_order_t::IOC);
        td->on_order(id + 5, order_result_t::ACCEPT, 0, false);
        td->on_order(id + 5, order_result_t::FILLED, -1, true);
    }
    SECTION("place win order")
    {
        td->reject_next();
        auto id = losswin->place_win_order(0, 10, 10, 20, 5);
        REQUIRE(!td->dequeue(place));
        md.bid[0].volume = md.ask[0].volume = 1;
        md.bid[0].price = md.ask[0].price = 10;
        losswin->recv(msg);
        REQUIRE(td->dequeue(place));
        REQUIRE(!test->dequeue(result));
        REQUIRE(!td->dequeue(place));
        REQUIRE(place.price() == 20);
        REQUIRE(place.volume() == -10);
        REQUIRE(place.time_condition() == place_order_t::GFD);
        td->on_order(id, order_result_t::ACCEPT, 0, false);
        td->on_order(id, order_result_t::FILLED, -10, true);
        REQUIRE(!test->dequeue(result));
        losswin->stop_order(id);
        REQUIRE(!test->dequeue(result));
        REQUIRE(!td->dequeue(abort));
        REQUIRE(!td->dequeue(place));
    }
    SECTION("place win order & stop")
    {
        td->reject_next();
        auto id = losswin->place_win_order(0, 10, 10, 20, 5);
        REQUIRE(!td->dequeue(place));
        losswin->stop_order(id);
        md.bid[0].volume = md.ask[0].volume = 1;
        md.bid[0].price = md.ask[0].price = 10;
        losswin->recv(msg);
        REQUIRE(!td->dequeue(place));
        REQUIRE(!test->dequeue(result));
        REQUIRE(!td->dequeue(place));
    }
    SECTION("place loss order")
    {
        td->reject_next();
        auto id = losswin->place_loss_order(0, 10, 10, 5);
        REQUIRE(!td->dequeue(place));
        losswin->recv(msg);
        REQUIRE(td->dequeue(place));
        REQUIRE(!test->dequeue(result));
        REQUIRE(!td->dequeue(place));
        REQUIRE(place.price() == 1);
        REQUIRE(place.volume() == -10);
        REQUIRE(place.time_condition() == place_order_t::IOC);
        td->on_order(id, order_result_t::ACCEPT, 0, false);
        td->on_order(id, order_result_t::PARTIAL, -6, true);
        td->reject_next();
        losswin->recv(msg);
        REQUIRE(!td->dequeue(place));
        losswin->recv(msg);
        REQUIRE(td->dequeue(place));
        REQUIRE(!test->dequeue(result));
        REQUIRE(!td->dequeue(place));
        REQUIRE(place.price() == 1);
        REQUIRE(place.volume() == -4);
        REQUIRE(place.time_condition() == place_order_t::IOC);
        td->on_order(id + 1, order_result_t::ACCEPT, 0, false);
        td->on_order(id + 1, order_result_t::FILLED, -1, true);
    }
}
