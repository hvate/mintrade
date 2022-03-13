/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Zyan Wu
 */

#include "md_fake.h"
#include "../i/receptor_i.h"
#include "time/calendar_time_t.h"
#include <protobuf/market_data_t.pb.h>
#include <protobuf/subscription_t.pb.h>
#include <catch.hpp>
#include <memory>
#include <chrono>
#include <thread>
#include <atomic>

using namespace ploutus::i;
using namespace ploutus::protobuf;
using namespace ploutus::time;
using namespace std;

namespace
{
    class fake_receiver_t: public receptor_i
    {
        public:
            virtual void recv(const msg_t & msg) override final
            {
                is_recv = true;
                if (msg.type == msg_t::ACK_MKT)
                {
                    result = *static_cast<const subscription_result_t*>(msg.buf);
                    return;
                }
                else if (msg.type == msg_t::PUB_MKT)
                {
                    data = *static_cast<const market_data_t *>(msg.buf);
                    return;
                }
                else if (msg.type == msg_t::AKU_MKT)
                {
                    return;
                }
                REQUIRE(false);
            }
            const subscription_result_t & get_result()
            {
                return result;
            }
            const market_data_t & get_data()
            {
                return data;
            }
            bool wait_recv(uint32_t timeout)
            {
                uint32_t time = 0;
                while(!is_recv)
                {
                    std::this_thread::sleep_for(
                            std::chrono::seconds(1));
                    if (++time > timeout)
                    {
                        return false;
                    }
                }
                return true;
            }
            void clear_recv()
            {
                is_recv = false;
            }
        private:
            subscription_result_t result;
            market_data_t data;
            std::atomic<bool> is_recv;
    };
}

static void _validate(const market_data_t & d1, const market_data_t & d2)
{
    REQUIRE(d1.contract() == d2.contract());
    REQUIRE(d1.timestamps().exchange() == d2.timestamps().exchange());
    REQUIRE(d1.timestamps().dataserver() < d2.timestamps().dataserver());
    REQUIRE(d1.lastprice() == d2.lastprice());
    REQUIRE(d1.turnover() == d2.turnover());
    REQUIRE(d1.openinterest() == d2.openinterest());
    REQUIRE(d1.bid(0).price() == d2.bid(0).price());
    REQUIRE(d1.bid(0).volume() == d2.bid(0).volume());
    REQUIRE(d1.ask(0).price() == d2.ask(0).price());
    REQUIRE(d1.ask(0).volume() == d2.ask(0).volume());
    REQUIRE(d1.max_price() == d2.max_price());
    REQUIRE(d1.min_price() == d2.min_price());
}

TEST_CASE("md", "[md]")
{
    using fake_md_t = fake::md_exchange_t;
    auto md = shared_ptr<fake_md_t>(new fake_md_t);
    auto rc = shared_ptr<fake_receiver_t>(new fake_receiver_t);
    subscription_t sub;
    sub.set_name("hahaha");
    msg_t msg = {msg_t::SUB_MKT, &sub};
    rc->clear_recv();
    md->send(msg, rc);
    REQUIRE(rc->wait_recv(10));
    REQUIRE(rc->get_result().name() == "hahaha");
    REQUIRE(rc->get_result().is_accept() == true);
    market_data_t data;
    data.set_contract("hahaha");
    data.mutable_timestamps()->set_exchange(1000);
    data.mutable_timestamps()->set_dataserver(
            calendar_time_t::local_time().nano_since_epoch());
    data.set_lastprice(123.123);
    data.set_turnover(456.456);
    data.set_openinterest(789);
    auto bid = data.add_bid();
    bid->set_price(321.321);
    bid->set_volume(654);
    auto ask = data.add_ask();
    ask->set_price(123.456);
    ask->set_volume(654321);
    data.set_max_price(987654321.987654321);
    data.set_min_price(123456789.123456789);
    rc->clear_recv();
    md->on_data(data);
    REQUIRE(rc->wait_recv(1));
    _validate(data, rc->get_data());
    auto rc2 = shared_ptr<fake_receiver_t>(new fake_receiver_t);
    rc2->clear_recv();
    md->send(msg, rc2);
    REQUIRE(rc2->wait_recv(10));
    REQUIRE(rc2->get_result().name() == "hahaha");
    REQUIRE(rc2->get_result().is_accept() == true);
    unsubscription_t uns;
    msg.type = msg_t::UNS_MKT;
    msg.buf = &uns;
    rc->clear_recv();
    md->send(msg, rc);
    REQUIRE(rc->wait_recv(1));
    data.set_lastprice(1111111.111111);
    rc2->clear_recv();
    rc->clear_recv();
    md->on_data(data);
    REQUIRE(rc2->wait_recv(1));
    _validate(data, rc2->get_data());
    REQUIRE(!rc->wait_recv(1));
    REQUIRE(rc->get_data().lastprice() != data.lastprice());
    REQUIRE(md->get_uns().size() == 0);
    rc2->clear_recv();
    md->send(msg, rc2);
    REQUIRE(rc2->wait_recv(1));
    REQUIRE(md->get_uns().size() == 1);
    REQUIRE(md->get_uns()[0] == "hahaha");
    rc2->clear_recv();
    rc->clear_recv();
    md->on_data(data);
    REQUIRE(!rc2->wait_recv(1));
    REQUIRE(!rc->wait_recv(1));
}
