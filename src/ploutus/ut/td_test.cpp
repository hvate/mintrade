/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Zyan Wu
 */

#include "td_fake.h"
#include "../i/receptor_i.h"
#include <protobuf/order_t.pb.h>
#include <catch.hpp>
#include <memory>

using namespace ploutus::i;
using namespace ploutus::protobuf;
using namespace std;

namespace
{
    class fake_receiver_t: public receptor_i
    {
        public:
            virtual void recv(const msg_t & msg) override final
            {
                REQUIRE(msg.type == msg_t::ORD_STS);
                result = *static_cast<const order_result_t*>(msg.buf);
            }
            const order_result_t & get_result()
            {
                return result;
            }
        private:
            order_result_t result;
    };
}


TEST_CASE("td", "[td]")
{
    using fake_td_t = fake::td_exchange_t;
    auto td = shared_ptr<fake_td_t>(new fake_td_t);
    auto rc = shared_ptr<fake_receiver_t>(new fake_receiver_t);
    place_order_t new_order;
    new_order.set_price(100.0);
    new_order.set_volume(10);
    msg_t msg = {msg_t::PLC_ORD, &new_order};
    td->send(msg, rc);
    REQUIRE(rc->get_result().status() == order_result_t::ACCEPT);
    REQUIRE(rc->get_result().local_id() == 0);
    REQUIRE(rc->get_result().done() == false);
    td->on_order(0, order_result_t::FILLED, 10, true);
    REQUIRE(rc->get_result().status() == order_result_t::FILLED);
    REQUIRE(rc->get_result().done() == true);
    REQUIRE(rc->get_result().volume() == 10);
    REQUIRE(rc->get_result().price() == 100.0);
    td->on_trade(0, 5, 50.0);
    REQUIRE(rc->get_result().status() == order_result_t::FILLED);
    REQUIRE(rc->get_result().done() == true);
    REQUIRE(rc->get_result().volume() == 10);
    REQUIRE(rc->get_result().price() == 100.0);
    td->on_trade(0, 5, 70.0);
    REQUIRE(rc->get_result().status() == order_result_t::FILLED);
    REQUIRE(rc->get_result().done() == true);
    REQUIRE(rc->get_result().volume() == 10);
    REQUIRE(rc->get_result().price() == 100.0);
}
