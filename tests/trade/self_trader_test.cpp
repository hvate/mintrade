/*
 * Unit tests for ploutus::trade::self_trader_t.
 */

#include <catch.hpp>
#include "fakeit.hpp"
#include <ploutus/trade/self_trade/self_trader_t.h>

#include <chrono>
#include <future>
#include <thread>
#include <vector>

using namespace std;
using namespace fakeit;
using namespace ploutus;
using namespace ploutus::trade;
using namespace ploutus::types;
using namespace ploutus::protobuf;

namespace
{
    static place_order_t new_place_order(
        uint64_t timestamp,
        int64_t volume,
        double price,
        place_order_t::time_condition_t time_cond)
    {
        place_order_t new_order;
        new_order.set_timestamp(timestamp);
        new_order.set_contract("");
        new_order.set_price(price);
        new_order.set_volume(volume);
        new_order.set_time_condition(time_cond);
        new_order.set_market_order(true);
        return new_order;
    }
} // namespace

TEST_CASE("self trader test", "[selftrade]")
{
    market_data_t md;
    Mock<ploutus::i::sender_i> mock_trader;
    Mock<ploutus::i::receptor_i> mock_receptor;
    Fake(Method(mock_trader, send));
    Fake(Method(mock_receptor, recv));
    shared_ptr<i::sender_i> trader(&mock_trader.get(), [](...){});
    shared_ptr<i::receptor_i> receptor(&mock_receptor.get(), [](...){});
    auto self_trader = make_shared<self_trader_t>(trader);

    msg_t mkt{msg_t::ACK_MKT, &md};
    self_trader->recv(mkt);
    mkt.type = msg_t::PUB_MKT;

    SECTION ("simple place order")
    {
        uint64_t time = 10;
        double price = 10;
        double volume = 10;
        auto new_order = new_place_order(time, volume, price, place_order_t::IOC);
        msg_t msg = {msg_t::PLC_ORD, &new_order};
        order_result_t result;
        When(Method(mock_receptor, recv)).Do(
                [&](const msg_t& resp)
                {
                    REQUIRE(resp.type == msg_t::ORD_STS);
                    result = *static_cast<order_result_t*>(resp.buf);
                    REQUIRE(result.local_id() == 0);
                    REQUIRE(result.contract() == "");
                    REQUIRE(result.status() == order_result_t::NEW);
                    REQUIRE(result.done() == false);
                    REQUIRE(result.time_condition() == place_order_t::IOC);
                    REQUIRE(result.target_px() == price);
                    REQUIRE(result.target_vo() == volume);
                });
        self_trader->send(msg, receptor);
        Verify(Method(mock_trader, send)).Never();
        Verify(Method(mock_receptor, recv)).Once();
        md.timestamps.exchange = 9;
        self_trader->recv(mkt);
        Verify(Method(mock_trader, send)).Never();
        Verify(Method(mock_receptor, recv)).Once();
        md.timestamps.exchange = 10;
        self_trader->recv(mkt);
        Verify(Method(mock_trader, send)).Never();
        Verify(Method(mock_receptor, recv)).Once();
        SECTION ("order is rejected at new")
        {
            When(Method(mock_trader, send)).AlwaysDo(
                  [&](const msg_t& resp, shared_ptr<i::receptor_i> receptor)
                  {
                        REQUIRE(resp.type == msg_t::PLC_ORD);
                        place_order_t& place = *static_cast<place_order_t*>(resp.buf);
                        REQUIRE(place.timestamp() == new_order.timestamp());
                        REQUIRE(place.price() == new_order.price());
                        REQUIRE(place.volume() == new_order.volume());
                        REQUIRE(place.time_condition() == new_order.time_condition());
                        REQUIRE(place.market_order() == new_order.market_order());
                        REQUIRE(receptor != nullptr);
                        result.set_local_id(result.local_id() + 100);
                        result.set_done(true);
                        result.set_reason(order_result_t::SELF_TRADE);
                        msg = msg_t{msg_t::ORD_STS, &result};
                        receptor->recv(msg);
                  });
            md.timestamps.exchange = 11;
            self_trader->recv(mkt);
            Verify(Method(mock_trader, send)).Once();
            Verify(Method(mock_receptor, recv)).Once();

            md.timestamps.exchange = 12;
            self_trader->recv(mkt);
            Verify(Method(mock_trader, send)).Twice();
            Verify(Method(mock_receptor, recv)).Once();

            md.timestamps.exchange = 13;
            self_trader->recv(mkt);
            Verify(Method(mock_trader, send)).Exactly(3);
            Verify(Method(mock_receptor, recv)).Once();
        }

        SECTION ("order is correctly newed.")
        {
            When(Method(mock_trader, send)).Do(
                  [&](const msg_t& resp, shared_ptr<i::receptor_i> receptor)
                  {
                        REQUIRE(resp.type == msg_t::PLC_ORD);
                        place_order_t& place = *static_cast<place_order_t*>(resp.buf);
                        REQUIRE(place.timestamp() == new_order.timestamp());
                        REQUIRE(place.price() == new_order.price());
                        REQUIRE(place.volume() == new_order.volume());
                        REQUIRE(place.time_condition() == new_order.time_condition());
                        REQUIRE(place.market_order() == new_order.market_order());
                        REQUIRE(receptor != nullptr);
                        result.set_local_id(result.local_id() + 100);
                        msg = msg_t{msg_t::ORD_STS, &result};
                        receptor->recv(msg);
                  });
            md.timestamps.exchange = 11;
            self_trader->recv(mkt);
            Verify(Method(mock_trader, send)).Once();
            Verify(Method(mock_receptor, recv)).Once();
            SECTION ("order is accepted & traded")
            {
                result.set_status(order_result_t::PARTIAL);
                result.set_done(true);
                result.set_price(9.9);
                result.set_volume(5);
            }

            SECTION ("order is rejected.!")
            {
                result.set_status(order_result_t::REJECT);
                result.set_done(true);
            }
            When(Method(mock_receptor, recv)).Do(
                    [&](const msg_t& resp)
                    {
                        REQUIRE(resp.type == msg_t::ORD_STS);
                        auto relayed_result = *static_cast<order_result_t*>(resp.buf);
                        REQUIRE(&relayed_result != &result);
                        REQUIRE(relayed_result.local_id() == (result.local_id() - 100));
                        REQUIRE(relayed_result.contract() == result.contract());
                        REQUIRE(relayed_result.status() == result.status());
                        REQUIRE(relayed_result.done() == result.done());
                        REQUIRE(relayed_result.time_condition() == result.time_condition());
                        REQUIRE(relayed_result.target_px() == result.target_px());
                        REQUIRE(relayed_result.target_vo() == result.target_vo());
                        REQUIRE(relayed_result.price() == result.price());
                        REQUIRE(relayed_result.volume() == result.volume());
                    });
            self_trader->recv(msg);
            Verify(Method(mock_receptor, recv)).Exactly(2);
            self_trader->recv(mkt);
            Verify(Method(mock_trader, send)).Once();
        }
    }

    SECTION ("single full self trade: same price")
    {
        uint64_t time = 10;
        double price = 10;
        double volume = 10;
        auto new_order = new_place_order(time, volume, price, place_order_t::IOC);
        msg_t msg = {msg_t::PLC_ORD, &new_order};
        order_result_t result;
        When(Method(mock_receptor, recv)).Do(
                [&](const msg_t& resp)
                {
                    REQUIRE(resp.type == msg_t::ORD_STS);
                    result = *static_cast<order_result_t*>(resp.buf);
                    REQUIRE(result.local_id() == 0);
                    REQUIRE(result.contract() == "");
                    REQUIRE(result.status() == order_result_t::NEW);
                    REQUIRE(result.done() == false);
                    REQUIRE(result.time_condition() == place_order_t::IOC);
                    REQUIRE(result.target_px() == price);
                    REQUIRE(result.target_vo() == volume);
                });
        self_trader->send(msg, receptor);
        Verify(Method(mock_trader, send)).Never();
        Verify(Method(mock_receptor, recv)).Once();

        volume = -10;
        new_order = new_place_order(time, volume, price, place_order_t::IOC);
        When(Method(mock_receptor, recv)).Do(
                [&](const msg_t& resp)
                {
                    REQUIRE(resp.type == msg_t::ORD_STS);
                    result = *static_cast<order_result_t*>(resp.buf);
                    REQUIRE(result.local_id() == 1);
                    REQUIRE(result.contract() == "");
                    REQUIRE(result.status() == order_result_t::NEW);
                    REQUIRE(result.done() == false);
                    REQUIRE(result.time_condition() == place_order_t::IOC);
                    REQUIRE(result.target_px() == price);
                    REQUIRE(result.target_vo() == volume);
                });
        self_trader->send(msg, receptor);
        Verify(Method(mock_trader, send)).Never();
        Verify(Method(mock_receptor, recv)).Twice();

        new_order = new_place_order(time, 20, 9, place_order_t::GFD);
        When(Method(mock_receptor, recv)).Do(
                [&](const msg_t& resp)
                {
                    REQUIRE(resp.type == msg_t::ORD_STS);
                    result = *static_cast<order_result_t*>(resp.buf);
                    REQUIRE(result.local_id() == 2);
                    REQUIRE(result.contract() == "");
                    REQUIRE(result.status() == order_result_t::NEW);
                    REQUIRE(result.done() == false);
                    REQUIRE(result.time_condition() == place_order_t::GFD);
                    REQUIRE(result.target_px() == 9);
                    REQUIRE(result.target_vo() == 20);
                });
        self_trader->send(msg, receptor);
        Verify(Method(mock_trader, send)).Never();
        Verify(Method(mock_receptor, recv)).Exactly(3);

        When(Method(mock_receptor, recv)).Do(
                [&](const msg_t& resp)
                {
                    REQUIRE(resp.type == msg_t::ORD_STS);
                    result = *static_cast<order_result_t*>(resp.buf);
                    REQUIRE(result.local_id() == 0);
                    REQUIRE(result.contract() == "");
                    REQUIRE(result.time_condition() == place_order_t::IOC);
                    REQUIRE(result.target_px() == price);
                    REQUIRE(result.target_vo() == -volume);
                    REQUIRE(result.status() == order_result_t::ACCEPT);
                    REQUIRE(result.done() == false);
                }).Do(
                [&](const msg_t& resp)
                {
                    REQUIRE(resp.type == msg_t::ORD_STS);
                    result = *static_cast<order_result_t*>(resp.buf);
                    REQUIRE(result.local_id() == 0);
                    REQUIRE(result.contract() == "");
                    REQUIRE(result.time_condition() == place_order_t::IOC);
                    REQUIRE(result.target_px() == price);
                    REQUIRE(result.target_vo() == -volume);
                    REQUIRE(result.status() == order_result_t::FILLED);
                    REQUIRE(result.done() == true);
                    REQUIRE(result.volume() == 10);
                    REQUIRE(result.price() == 10);
                    REQUIRE(result.remain_volume() == 0);
                    REQUIRE(result.filled_volume() == 10);
                    REQUIRE(result.cancel_volume() == 0);
                    REQUIRE(result.avg_filled_px() == 10);
                }).Do(
                [&](const msg_t& resp)
                {
                    REQUIRE(resp.type == msg_t::ORD_STS);
                    result = *static_cast<order_result_t*>(resp.buf);
                    REQUIRE(result.local_id() == 1);
                    REQUIRE(result.contract() == "");
                    REQUIRE(result.time_condition() == place_order_t::IOC);
                    REQUIRE(result.target_px() == price);
                    REQUIRE(result.target_vo() == volume);
                    REQUIRE(result.status() == order_result_t::ACCEPT);
                    REQUIRE(result.done() == false);
                }).Do(
                [&](const msg_t& resp)
                {
                    REQUIRE(resp.type == msg_t::ORD_STS);
                    result = *static_cast<order_result_t*>(resp.buf);
                    REQUIRE(result.local_id() == 1);
                    REQUIRE(result.contract() == "");
                    REQUIRE(result.time_condition() == place_order_t::IOC);
                    REQUIRE(result.target_px() == price);
                    REQUIRE(result.target_vo() == volume);
                    REQUIRE(result.status() == order_result_t::FILLED);
                    REQUIRE(result.done() == true);
                    REQUIRE(result.volume() == -10);
                    REQUIRE(result.price() == 10);
                    REQUIRE(result.remain_volume() == 0);
                    REQUIRE(result.filled_volume() == -10);
                    REQUIRE(result.cancel_volume() == 0);
                    REQUIRE(result.avg_filled_px() == 10);
                });
        When(Method(mock_trader, send)).Do(
              [&](const msg_t& resp, shared_ptr<i::receptor_i> receptor)
              {
                    REQUIRE(resp.type == msg_t::PLC_ORD);
                    place_order_t& place = *static_cast<place_order_t*>(resp.buf);
                    REQUIRE(place.timestamp() == new_order.timestamp());
                    REQUIRE(place.price() == new_order.price());
                    REQUIRE(place.volume() == new_order.volume());
                    REQUIRE(place.time_condition() == new_order.time_condition());
                    REQUIRE(place.market_order() == new_order.market_order());
                    REQUIRE(receptor != nullptr);
              });

        md.timestamps.exchange = 11;
        self_trader->recv(mkt);

        Verify(Method(mock_receptor, recv)).Exactly(7);
        Verify(Method(mock_trader, send)).Once();

        md.timestamps.exchange = 11;
        self_trader->recv(mkt);
        Verify(Method(mock_receptor, recv)).Exactly(7);
        Verify(Method(mock_trader, send)).Once();
    }

    SECTION ("single partial self trade: diff price")
    {
        uint64_t time = 10;
        double price = 11;
        double volume = 10;
        auto new_order = new_place_order(time, volume, price, place_order_t::IOC);
        msg_t msg = {msg_t::PLC_ORD, &new_order};
        order_result_t result;
        When(Method(mock_receptor, recv)).Do(
                [&](const msg_t& resp)
                {
                    REQUIRE(resp.type == msg_t::ORD_STS);
                    result = *static_cast<order_result_t*>(resp.buf);
                    REQUIRE(result.local_id() == 0);
                    REQUIRE(result.contract() == "");
                    REQUIRE(result.status() == order_result_t::NEW);
                    REQUIRE(result.done() == false);
                    REQUIRE(result.time_condition() == place_order_t::IOC);
                    REQUIRE(result.target_px() == price);
                    REQUIRE(result.target_vo() == volume);
                });
        self_trader->send(msg, receptor);
        Verify(Method(mock_trader, send)).Never();
        Verify(Method(mock_receptor, recv)).Once();

        volume = -5;
        price = 9;
        new_order = new_place_order(time, volume, price, place_order_t::GFD);
        When(Method(mock_receptor, recv)).Do(
                [&](const msg_t& resp)
                {
                    REQUIRE(resp.type == msg_t::ORD_STS);
                    result = *static_cast<order_result_t*>(resp.buf);
                    REQUIRE(result.local_id() == 1);
                    REQUIRE(result.contract() == "");
                    REQUIRE(result.status() == order_result_t::NEW);
                    REQUIRE(result.done() == false);
                    REQUIRE(result.time_condition() == place_order_t::GFD);
                    REQUIRE(result.target_px() == price);
                    REQUIRE(result.target_vo() == volume);
                });
        self_trader->send(msg, receptor);
        Verify(Method(mock_trader, send)).Never();
        Verify(Method(mock_receptor, recv)).Twice();

        new_order = new_place_order(time, 20, 8, place_order_t::GFD);
        When(Method(mock_receptor, recv)).Do(
                [&](const msg_t& resp)
                {
                    REQUIRE(resp.type == msg_t::ORD_STS);
                    result = *static_cast<order_result_t*>(resp.buf);
                    REQUIRE(result.local_id() == 2);
                    REQUIRE(result.contract() == "");
                    REQUIRE(result.status() == order_result_t::NEW);
                    REQUIRE(result.done() == false);
                    REQUIRE(result.time_condition() == place_order_t::GFD);
                    REQUIRE(result.target_px() == 8);
                    REQUIRE(result.target_vo() == 20);
                });
        self_trader->send(msg, receptor);
        Verify(Method(mock_trader, send)).Never();
        Verify(Method(mock_receptor, recv)).Exactly(3);

        When(Method(mock_receptor, recv)).Do(
                [&](const msg_t& resp)
                {
                    REQUIRE(resp.type == msg_t::ORD_STS);
                    result = *static_cast<order_result_t*>(resp.buf);
                    REQUIRE(result.local_id() == 0);
                    REQUIRE(result.contract() == "");
                    REQUIRE(result.time_condition() == place_order_t::IOC);
                    REQUIRE(result.target_px() == 11);
                    REQUIRE(result.target_vo() == 10);
                    REQUIRE(result.status() == order_result_t::ACCEPT);
                    REQUIRE(result.done() == false);
                }).Do(
                [&](const msg_t& resp)
                {
                    // 买单内部成交 5 手（中间价 10），剩余 5 手待转发 Ts：增量回报不能省略
                    REQUIRE(resp.type == msg_t::ORD_STS);
                    result = *static_cast<order_result_t*>(resp.buf);
                    REQUIRE(result.local_id() == 0);
                    REQUIRE(result.status() == order_result_t::PARTIAL);
                    REQUIRE(result.done() == false);
                    REQUIRE(result.volume() == 5);
                    REQUIRE(result.price() == 10);
                    REQUIRE(result.filled_volume() == 5);
                    REQUIRE(result.remain_volume() == 5);
                }).Do(
                [&](const msg_t& resp)
                {
                    REQUIRE(resp.type == msg_t::ORD_STS);
                    result = *static_cast<order_result_t*>(resp.buf);
                    REQUIRE(result.local_id() == 1);
                    REQUIRE(result.contract() == "");
                    REQUIRE(result.time_condition() == place_order_t::GFD);
                    REQUIRE(result.target_px() == 9);
                    REQUIRE(result.target_vo() == -5);
                    REQUIRE(result.status() == order_result_t::ACCEPT);
                    REQUIRE(result.done() == false);
                }).Do(
                [&](const msg_t& resp)
                {
                    REQUIRE(resp.type == msg_t::ORD_STS);
                    result = *static_cast<order_result_t*>(resp.buf);
                    REQUIRE(result.local_id() == 1);
                    REQUIRE(result.contract() == "");
                    REQUIRE(result.time_condition() == place_order_t::GFD);
                    REQUIRE(result.target_px() == 9);
                    REQUIRE(result.target_vo() == -5);
                    REQUIRE(result.status() == order_result_t::FILLED);
                    REQUIRE(result.done() == true);
                    REQUIRE(result.volume() == -5);
                    REQUIRE(result.price() == 10);
                    REQUIRE(result.remain_volume() == 0);
                    REQUIRE(result.filled_volume() == -5);
                    REQUIRE(result.cancel_volume() == 0);
                    REQUIRE(result.avg_filled_px() == 10);
                });
        SECTION ("reject the order at new")
        {
            for (int i = 0; i < 3; ++i)
            {
                When(Method(mock_trader, send)).Do(
                      [&](const msg_t& resp, shared_ptr<i::receptor_i> receptor)
                      {
                            REQUIRE(resp.type == msg_t::PLC_ORD);
                            place_order_t& place = *static_cast<place_order_t*>(resp.buf);
                            REQUIRE(place.timestamp() == 10);
                            REQUIRE(place.price() == 11);
                            REQUIRE(place.volume() == 5);
                            REQUIRE(place.time_condition() == place_order_t::IOC);
                            REQUIRE(place.market_order() == new_order.market_order());
                            REQUIRE(receptor != nullptr);
                            result.set_status(order_result_t::NEW);
                            result.set_local_id(result.local_id() + 100);
                            result.set_done(true);
                            result.set_reason(order_result_t::SELF_TRADE);
                            msg = msg_t{msg_t::ORD_STS, &result};
                            receptor->recv(msg);
                      }).Do(
                      [&](const msg_t& resp, shared_ptr<i::receptor_i> receptor)
                      {
                            REQUIRE(resp.type == msg_t::PLC_ORD);
                            place_order_t& place = *static_cast<place_order_t*>(resp.buf);
                            REQUIRE(place.timestamp() == 10);
                            REQUIRE(place.price() == 8);
                            REQUIRE(place.volume() == 20);
                            REQUIRE(place.time_condition() == place_order_t::GFD);
                            REQUIRE(place.market_order() == new_order.market_order());
                            REQUIRE(receptor != nullptr);
                            result.set_local_id(result.local_id() + 200);
                            result.set_done(true);
                            result.set_reason(order_result_t::SELF_TRADE);
                            msg = msg_t{msg_t::ORD_STS, &result};
                            receptor->recv(msg);
                      });

                md.timestamps.exchange = 11 + i;
                self_trader->recv(mkt);
                Verify(Method(mock_trader, send)).Exactly(2 + i * 2);
                Verify(Method(mock_receptor, recv)).Exactly(7);
            }
        }

        SECTION ("correctly new the partial order.")
        {
            When(Method(mock_trader, send)).Do(
                    [&](const msg_t& resp, shared_ptr<i::receptor_i> receptor)
                    {
                        REQUIRE(resp.type == msg_t::PLC_ORD);
                        place_order_t& place = *static_cast<place_order_t*>(resp.buf);
                        REQUIRE(place.timestamp() == new_order.timestamp());
                        REQUIRE(place.price() == 11);
                        REQUIRE(place.volume() == 5);
                        REQUIRE(place.time_condition() == place_order_t::IOC);
                        REQUIRE(place.market_order() == new_order.market_order());
                        REQUIRE(receptor != nullptr);
                        result.set_local_id(100);
                        result.set_contract("");
                        result.set_time_condition(place_order_t::IOC);
                        result.set_target_px(11);
                        result.set_target_vo(5);
                        result.set_status(order_result_t::NEW);
                        result.set_done(false);
                        result.set_remain_volume(5);
                        msg_t msg{msg_t::ORD_STS, &result};
                        receptor->recv(msg);
                    }).Do(
                        [&](const msg_t& resp, shared_ptr<i::receptor_i> receptor)
                        {
                        REQUIRE(resp.type == msg_t::PLC_ORD);
                        place_order_t& place = *static_cast<place_order_t*>(resp.buf);
                        REQUIRE(place.timestamp() == new_order.timestamp());
                        REQUIRE(place.price() == new_order.price());
                        REQUIRE(place.volume() == new_order.volume());
                        REQUIRE(place.time_condition() == new_order.time_condition());
                        REQUIRE(place.market_order() == new_order.market_order());
                        REQUIRE(receptor != nullptr);
                    });

            md.timestamps.exchange = 11;
            self_trader->recv(mkt);

            Verify(Method(mock_receptor, recv)).Exactly(7);
            Verify(Method(mock_trader, send)).Twice();

            md.timestamps.exchange = 11;
            self_trader->recv(mkt);
            Verify(Method(mock_receptor, recv)).Exactly(7);
            Verify(Method(mock_trader, send)).Twice();

            SECTION ("reject partial order")
            {
                result.set_status(order_result_t::REJECT);
                result.set_done(true);
                msg_t msg{msg_t::ORD_STS, &result};
                When(Method(mock_receptor, recv)).Do(
                        [&](const msg_t& resp)
                        {
                            REQUIRE(resp.type == msg_t::ORD_STS);
                            auto r= *static_cast<order_result_t*>(resp.buf);
                            REQUIRE(r.local_id() == 0);
                            REQUIRE(r.contract() == "");
                            REQUIRE(r.time_condition() == place_order_t::IOC);
                            REQUIRE(r.target_px() == 11);
                            REQUIRE(r.target_vo() == 10);
                            REQUIRE(r.status() == order_result_t::PARTIAL);
                            REQUIRE(r.done() == true);
                            REQUIRE(r.volume() == 0);
                            REQUIRE(r.price() == 0);
                            REQUIRE(r.cancel() == 5);
                            REQUIRE(r.remain_volume() == 0);
                            REQUIRE(r.filled_volume() == 5);
                            REQUIRE(r.cancel_volume() == 5);
                            REQUIRE(r.avg_filled_px() == 10);
                        });
                self_trader->recv(msg);
            }

            SECTION ("accept partial order")
            {
                result.set_status(order_result_t::ACCEPT);
                result.set_exchange_id("HOHOHOHO");
                msg_t msg{msg_t::ORD_STS, &result};
                self_trader->recv(msg);
                Verify(Method(mock_receptor, recv)).Exactly(7);
                Verify(Method(mock_trader, send)).Twice();
                SECTION ("complete partial order")
                {
                    result.set_price(9);
                    result.set_volume(5);
                    result.set_remain_volume(0);
                    result.set_cancel_volume(0);
                    result.set_filled_volume(5);
                    result.set_avg_filled_px(9);
                    result.set_done(true);
                    result.set_status(order_result_t::FILLED);
                    When(Method(mock_receptor, recv)).Do(
                            [&](const msg_t& resp)
                            {
                                REQUIRE(resp.type == msg_t::ORD_STS);
                                auto r= *static_cast<order_result_t*>(resp.buf);
                                REQUIRE(r.exchange_id() == "HOHOHOHO");
                                REQUIRE(r.local_id() == 0);
                                REQUIRE(r.contract() == "");
                                REQUIRE(r.time_condition() == place_order_t::IOC);
                                REQUIRE(r.target_px() == 11);
                                REQUIRE(r.target_vo() == 10);
                                REQUIRE(r.status() == order_result_t::FILLED);
                                REQUIRE(r.done() == true);
                                REQUIRE(r.volume() == 5);
                                REQUIRE(r.price() == 9);
                                REQUIRE(r.remain_volume() == 0);
                                REQUIRE(r.filled_volume() == 10);
                                REQUIRE(r.cancel_volume() == 0);
                                REQUIRE(r.avg_filled_px() == 9.5);
                            });
                }

                SECTION ("partially complete partial order")
                {
                    result.set_price(8);
                    result.set_volume(3);
                    result.set_remain_volume(0);
                    result.set_cancel_volume(2);
                    result.set_filled_volume(3);
                    result.set_avg_filled_px(8);
                    result.set_done(true);
                    result.set_status(order_result_t::PARTIAL);
                    When(Method(mock_receptor, recv)).Do(
                            [&](const msg_t& resp)
                            {
                                REQUIRE(resp.type == msg_t::ORD_STS);
                                auto r= *static_cast<order_result_t*>(resp.buf);
                                REQUIRE(r.exchange_id() == "HOHOHOHO");
                                REQUIRE(r.local_id() == 0);
                                REQUIRE(r.contract() == "");
                                REQUIRE(r.time_condition() == place_order_t::IOC);
                                REQUIRE(r.target_px() == 11);
                                REQUIRE(r.target_vo() == 10);
                                REQUIRE(r.status() == order_result_t::PARTIAL);
                                REQUIRE(r.done() == true);
                                REQUIRE(r.volume() == 3);
                                REQUIRE(r.price() == 8);
                                REQUIRE(r.cancel() == 2);
                                REQUIRE(r.remain_volume() == 0);
                                REQUIRE(r.filled_volume() == 8);
                                REQUIRE(r.cancel_volume() == 2);
                                REQUIRE(r.avg_filled_px() == (3 * 8 + 10 * 5)/8.0);
                            });
                }

                self_trader->recv(msg);
            }

            Verify(Method(mock_receptor, recv)).Exactly(8);
            Verify(Method(mock_trader, send)).Twice();
        }
    }

    SECTION ("cancel waiting GFD order")
    {
        uint64_t time = 20;
        double price = 10;
        int64_t volume = 10;
        auto new_order = new_place_order(time, volume, price, place_order_t::GFD);
        msg_t msg = {msg_t::PLC_ORD, &new_order};
        order_result_t result;
        When(Method(mock_receptor, recv)).Do(
                [&](const msg_t& resp)
                {
                    REQUIRE(resp.type == msg_t::ORD_STS);
                    result = *static_cast<order_result_t*>(resp.buf);
                    REQUIRE(result.local_id() == 0);
                    REQUIRE(result.status() == order_result_t::NEW);
                    REQUIRE(result.done() == false);
                    REQUIRE(result.time_condition() == place_order_t::GFD);
                });
        self_trader->send(msg, receptor);
        Verify(Method(mock_trader, send)).Never();
        Verify(Method(mock_receptor, recv)).Once();

        cancel_order_t cancel;
        cancel.set_local_id(0);
        msg_t abt = {msg_t::ABT_ORD, &cancel};
        When(Method(mock_receptor, recv)).Do(
                [&](const msg_t& resp)
                {
                    REQUIRE(resp.type == msg_t::ORD_STS);
                    auto r = *static_cast<order_result_t*>(resp.buf);
                    REQUIRE(r.local_id() == 0);
                    REQUIRE(r.status() == order_result_t::CANCEL);
                    REQUIRE(r.done() == true);
                    REQUIRE(r.cancel_volume() == volume);
                });
        self_trader->send(abt, receptor);
        Verify(Method(mock_trader, send)).Never();
        Verify(Method(mock_receptor, recv)).Exactly(2);
    }

    SECTION ("cancel forwarded order")
    {
        uint64_t time = 10;
        double price = 10;
        double volume = 10;
        auto new_order = new_place_order(time, volume, price, place_order_t::GFD);
        msg_t msg = {msg_t::PLC_ORD, &new_order};
        order_result_t result;
        When(Method(mock_receptor, recv)).Do(
                [&](const msg_t& resp)
                {
                    REQUIRE(resp.type == msg_t::ORD_STS);
                    result = *static_cast<order_result_t*>(resp.buf);
                    REQUIRE(result.local_id() == 0);
                    REQUIRE(result.status() == order_result_t::NEW);
                });
        self_trader->send(msg, receptor);

        const uint64_t ts_local_id = 100;
        When(Method(mock_trader, send)).Do(
              [&](const msg_t& resp, shared_ptr<i::receptor_i> recv_receptor)
              {
                    REQUIRE(resp.type == msg_t::PLC_ORD);
                    REQUIRE(recv_receptor != nullptr);
                    result.set_local_id(ts_local_id);
                    result.set_status(order_result_t::NEW);
                    result.set_done(false);
                    result.set_exchange_id("EXCH001");
                    msg_t ord_msg{msg_t::ORD_STS, &result};
                    recv_receptor->recv(ord_msg);
              });
        md.timestamps.exchange = 11;
        self_trader->recv(mkt);
        Verify(Method(mock_trader, send)).Once();

        cancel_order_t cancel;
        cancel.set_local_id(0);
        msg_t abt = {msg_t::ABT_ORD, &cancel};
        When(Method(mock_trader, send)).Do(
              [&](const msg_t& resp, shared_ptr<i::receptor_i> recv_receptor)
              {
                    REQUIRE(resp.type == msg_t::ABT_ORD);
                    auto& ts_cancel = *static_cast<cancel_order_t*>(resp.buf);
                    REQUIRE(ts_cancel.local_id() == ts_local_id);
                    REQUIRE(ts_cancel.exchange_id() == "EXCH001");
                    REQUIRE(recv_receptor != nullptr);
              });
        self_trader->send(abt, receptor);
        Verify(Method(mock_trader, send)).Exactly(2);
    }

    SECTION ("reject cancel for unknown local id")
    {
        cancel_order_t cancel;
        cancel.set_local_id(999);
        msg_t abt = {msg_t::ABT_ORD, &cancel};
        When(Method(mock_receptor, recv)).Do(
                [&](const msg_t& resp)
                {
                    REQUIRE(resp.type == msg_t::ORD_STS);
                    auto r = *static_cast<order_result_t*>(resp.buf);
                    REQUIRE(r.local_id() == 999);
                    REQUIRE(r.status() == order_result_t::REJECT);
                    REQUIRE(r.done() == true);
                });
        self_trader->send(abt, receptor);
        Verify(Method(mock_trader, send)).Never();
        Verify(Method(mock_receptor, recv)).Once();
    }

    SECTION ("multiple partial self trade: diff price")
    {
        uint64_t order_cnt  = 0;
        uint64_t time = 10;
        for (int64_t volume = 7; volume <= 10; ++volume)
        {
            double price = volume;
            auto new_order = new_place_order(time, volume, price, place_order_t::IOC);
            msg_t msg = {msg_t::PLC_ORD, &new_order};
            When(Method(mock_receptor, recv)).Do(
                    [&](const msg_t& resp)
                    {
                        REQUIRE(resp.type == msg_t::ORD_STS);
                        auto result = *static_cast<order_result_t*>(resp.buf);
                        REQUIRE(result.local_id() == order_cnt++);
                        REQUIRE(result.contract() == "");
                        REQUIRE(result.status() == order_result_t::NEW);
                        REQUIRE(result.done() == false);
                        REQUIRE(result.time_condition() == place_order_t::IOC);
                        REQUIRE(result.target_px() == price);
                        REQUIRE(result.target_vo() == volume);
                    });
            self_trader->send(msg, receptor);
            Verify(Method(mock_trader, send)).Never();
            Verify(Method(mock_receptor, recv)).Exactly(order_cnt);
        }

        for (int64_t volume = 8; volume <= 11; ++volume)
        {
            double price = volume;
            auto new_order = new_place_order(time, volume - 20, price, place_order_t::GFD);
            msg_t msg = {msg_t::PLC_ORD, &new_order};
            When(Method(mock_receptor, recv)).Do(
                    [&](const msg_t& resp)
                    {
                        REQUIRE(resp.type == msg_t::ORD_STS);
                        auto result = *static_cast<order_result_t*>(resp.buf);
                        REQUIRE(result.local_id() == order_cnt++);
                        REQUIRE(result.contract() == "");
                        REQUIRE(result.status() == order_result_t::NEW);
                        REQUIRE(result.done() == false);
                        REQUIRE(result.time_condition() == place_order_t::GFD);
                        REQUIRE(result.target_px() == price);
                        REQUIRE(result.target_vo() == (volume - 20));
                    });
            self_trader->send(msg, receptor);
            Verify(Method(mock_trader, send)).Never();
            Verify(Method(mock_receptor, recv)).Exactly(order_cnt);
        }

        When(Method(mock_receptor, recv)).Do(
                [&](const msg_t& resp)
                {
                    REQUIRE(resp.type == msg_t::ORD_STS);
                    auto result = *static_cast<order_result_t*>(resp.buf);
                    REQUIRE(result.local_id() == 3);
                    REQUIRE(result.contract() == "");
                    REQUIRE(result.time_condition() == place_order_t::IOC);
                    REQUIRE(result.target_px() == 10);
                    REQUIRE(result.target_vo() == 10);
                    REQUIRE(result.status() == order_result_t::ACCEPT);
                    REQUIRE(result.done() == false);
                }).Do(
                [&](const msg_t& resp)
                {
                    REQUIRE(resp.type == msg_t::ORD_STS);
                    auto result = *static_cast<order_result_t*>(resp.buf);
                    REQUIRE(result.local_id() == 3);
                    REQUIRE(result.contract() == "");
                    REQUIRE(result.time_condition() == place_order_t::IOC);
                    REQUIRE(result.target_px() == 10);
                    REQUIRE(result.target_vo() == 10);
                    REQUIRE(result.status() == order_result_t::FILLED);
                    REQUIRE(result.done() == true);
                    REQUIRE(result.volume() == 10);
                    REQUIRE(result.price() == 9);
                    REQUIRE(result.remain_volume() == 0);
                    REQUIRE(result.filled_volume() == 10);
                    REQUIRE(result.cancel_volume() == 0);
                    REQUIRE(result.avg_filled_px() == 9);
                }).Do(
                [&](const msg_t& resp)
                {
                    REQUIRE(resp.type == msg_t::ORD_STS);
                    auto result = *static_cast<order_result_t*>(resp.buf);
                    REQUIRE(result.local_id() == 4);
                    REQUIRE(result.contract() == "");
                    REQUIRE(result.time_condition() == place_order_t::GFD);
                    REQUIRE(result.target_px() == 8);
                    REQUIRE(result.target_vo() == -12);
                    REQUIRE(result.status() == order_result_t::ACCEPT);
                    REQUIRE(result.done() == false);
                }).Do(
                [&](const msg_t& resp)
                {
                    REQUIRE(resp.type == msg_t::ORD_STS);
                    auto result = *static_cast<order_result_t*>(resp.buf);
                    REQUIRE(result.local_id() == 4);
                    REQUIRE(result.contract() == "");
                    REQUIRE(result.time_condition() == place_order_t::GFD);
                    REQUIRE(result.target_px() == 8);
                    REQUIRE(result.target_vo() == -12);
                    REQUIRE(result.status() == order_result_t::PARTIAL);
                    REQUIRE(result.done() == false);
                    REQUIRE(result.volume() == -10);
                    REQUIRE(result.price() == 9);
                    REQUIRE(result.remain_volume() == -2);
                    REQUIRE(result.filled_volume() == -10);
                    REQUIRE(result.cancel_volume() == 0);
                    REQUIRE(result.avg_filled_px() == 9);
                }).Do(
                [&](const msg_t& resp)
                {
                    REQUIRE(resp.type == msg_t::ORD_STS);
                    auto result = *static_cast<order_result_t*>(resp.buf);
                    REQUIRE(result.local_id() == 2);
                    REQUIRE(result.contract() == "");
                    REQUIRE(result.time_condition() == place_order_t::IOC);
                    REQUIRE(result.target_px() == 9);
                    REQUIRE(result.target_vo() == 9);
                    REQUIRE(result.status() == order_result_t::ACCEPT);
                    REQUIRE(result.done() == false);
                }).Do(
                [&](const msg_t& resp)
                {
                    // 买单 2 与卖单 4 剩余 2 手按 8.5 内部成交，增量回报不能省略
                    REQUIRE(resp.type == msg_t::ORD_STS);
                    auto result = *static_cast<order_result_t*>(resp.buf);
                    REQUIRE(result.local_id() == 2);
                    REQUIRE(result.status() == order_result_t::PARTIAL);
                    REQUIRE(result.done() == false);
                    REQUIRE(result.volume() == 2);
                    REQUIRE(result.price() == 8.5);
                    REQUIRE(result.filled_volume() == 2);
                    REQUIRE(result.remain_volume() == 7);
                }).Do(
                [&](const msg_t& resp)
                {
                    REQUIRE(resp.type == msg_t::ORD_STS);
                    auto result = *static_cast<order_result_t*>(resp.buf);
                    REQUIRE(result.local_id() == 4);
                    REQUIRE(result.contract() == "");
                    REQUIRE(result.time_condition() == place_order_t::GFD);
                    REQUIRE(result.target_px() == 8);
                    REQUIRE(result.target_vo() == -12);
                    REQUIRE(result.status() == order_result_t::FILLED);
                    REQUIRE(result.done() == true);
                    REQUIRE(result.volume() == -2);
                    REQUIRE(result.price() == 8.5);
                    REQUIRE(result.remain_volume() == 0);
                    REQUIRE(result.filled_volume() == -12);
                    REQUIRE(result.cancel_volume() == 0);
                    REQUIRE(result.avg_filled_px() == ((10 * 9 + 2 * 8.5) / 12));
                }).Do(
                [&](const msg_t& resp)
                {
                    REQUIRE(resp.type == msg_t::ORD_STS);
                    auto result = *static_cast<order_result_t*>(resp.buf);
                    REQUIRE(result.local_id() == 2);
                    REQUIRE(result.contract() == "");
                    REQUIRE(result.time_condition() == place_order_t::IOC);
                    REQUIRE(result.target_px() == 9);
                    REQUIRE(result.target_vo() == 9);
                    REQUIRE(result.status() == order_result_t::FILLED);
                    REQUIRE(result.done() == true);
                    REQUIRE(result.volume() == 7);
                    REQUIRE(result.price() == 9);
                    REQUIRE(result.remain_volume() == 0);
                    REQUIRE(result.filled_volume() == 9);
                    REQUIRE(result.cancel_volume() == 0);
                    REQUIRE(result.avg_filled_px() == ((7 * 9 + 2 * 8.5) / 9));
                }).Do(
                [&](const msg_t& resp)
                {
                    REQUIRE(resp.type == msg_t::ORD_STS);
                    auto result = *static_cast<order_result_t*>(resp.buf);
                    REQUIRE(result.local_id() == 5);
                    REQUIRE(result.contract() == "");
                    REQUIRE(result.time_condition() == place_order_t::GFD);
                    REQUIRE(result.target_px() == 9);
                    REQUIRE(result.target_vo() == -11);
                    REQUIRE(result.status() == order_result_t::ACCEPT);
                    REQUIRE(result.done() == false);
                }).Do(
                [&](const msg_t& resp)
                {
                    REQUIRE(resp.type == msg_t::ORD_STS);
                    auto result = *static_cast<order_result_t*>(resp.buf);
                    REQUIRE(result.local_id() == 5);
                    REQUIRE(result.contract() == "");
                    REQUIRE(result.time_condition() == place_order_t::GFD);
                    REQUIRE(result.target_px() == 9);
                    REQUIRE(result.target_vo() == -11);
                    REQUIRE(result.status() == order_result_t::PARTIAL);
                    REQUIRE(result.done() == false);
                    REQUIRE(result.volume() == -7);
                    REQUIRE(result.price() == 9);
                    REQUIRE(result.remain_volume() == -4);
                    REQUIRE(result.filled_volume() == -7);
                    REQUIRE(result.cancel_volume() == 0);
                    REQUIRE(result.avg_filled_px() == 9);
                });

        When(Method(mock_trader, send)).AlwaysReturn();

        md.timestamps.exchange = 11;
        self_trader->recv(mkt);

        Verify(Method(mock_receptor, recv)).Exactly(18);
        Verify(Method(mock_trader, send)).Exactly(5);
        return;
    }
}

TEST_CASE("new_self_trader keeps one instance per ts and contract", "[selftrade]")
{
    Mock<ploutus::i::sender_i> mock_ts_a;
    Mock<ploutus::i::sender_i> mock_ts_b;
    Mock<ploutus::i::sender_i> mock_ss;
    Fake(Method(mock_ts_a, send));
    Fake(Method(mock_ts_b, send));
    Fake(Method(mock_ss, send));
    shared_ptr<i::sender_i> ts_a(&mock_ts_a.get(), [](...){});
    shared_ptr<i::sender_i> ts_b(&mock_ts_b.get(), [](...){});
    shared_ptr<i::sender_i> ss(&mock_ss.get(), [](...){});

    auto a1 = self_trader_t::new_self_trader("rb1705", ts_a, ss);
    auto a2 = self_trader_t::new_self_trader("rb1705", ts_a, ss);
    auto b1 = self_trader_t::new_self_trader("rb1705", ts_b, ss);
    auto a_other = self_trader_t::new_self_trader("rb1710", ts_a, ss);

    REQUIRE(a1 == a2);
    REQUIRE(a1 != b1);
    REQUIRE(a1 != a_other);
    Verify(Method(mock_ss, send)).Exactly(3);

}

namespace
{
    // 收到第一笔成交后，在回调里立刻再下一单（模拟 losswin 主单成交后挂止盈单）。
    class reentrant_receptor_t : public i::receptor_i
    {
        public:
            std::weak_ptr<self_trader_t> trader;
            std::vector<order_result_t> results;
            bool placed_follow_up = false;

            void recv(const msg_t& msg) override
            {
                const auto& result = *static_cast<const order_result_t*>(msg.buf);
                results.push_back(result);
                if (!placed_follow_up && result.filled_volume() != 0)
                {
                    placed_follow_up = true;
                    auto follow_up = new_place_order(20, 1, 9, place_order_t::IOC);
                    msg_t place = { msg_t::PLC_ORD, &follow_up };
                    trader.lock()->send(place, shared_from_receptor());
                }
            }

            std::shared_ptr<i::receptor_i> self;
            std::shared_ptr<i::receptor_i> shared_from_receptor() { return self; }
    };
} // namespace

TEST_CASE("self trader lets the strategy place orders from inside a fill callback", "[selftrade]")
{
    market_data_t md;
    Mock<ploutus::i::sender_i> mock_ts;
    Fake(Method(mock_ts, send));
    shared_ptr<i::sender_i> ts(&mock_ts.get(), [](...){});
    auto self_trader = make_shared<self_trader_t>(ts);
    msg_t ack{ msg_t::ACK_MKT, &md };
    self_trader->recv(ack);

    auto receptor = make_shared<reentrant_receptor_t>();
    receptor->trader = self_trader;
    receptor->self = receptor;

    auto buy = new_place_order(10, 1, 10, place_order_t::IOC);
    auto sell = new_place_order(10, -1, 10, place_order_t::IOC);
    msg_t buy_msg = { msg_t::PLC_ORD, &buy };
    msg_t sell_msg = { msg_t::PLC_ORD, &sell };
    self_trader->send(buy_msg, receptor);
    self_trader->send(sell_msg, receptor);

    // 撮合不能持锁回调：回调里再下单会对同一把 std::mutex 重复加锁而卡死；
    // 放到独立线程里跑，超时即判失败，避免整个测试进程挂住
    auto done = std::make_shared<std::promise<void>>();
    auto finished = done->get_future();
    std::thread([self_trader, done, &md]
    {
        md.timestamps.exchange = 10;
        msg_t mkt{ msg_t::PUB_MKT, &md };
        self_trader->recv(mkt);
        done->set_value();
    }).detach();
    REQUIRE(finished.wait_for(std::chrono::seconds(5)) == std::future_status::ready);

    REQUIRE(receptor->placed_follow_up);
    // 两笔 NEW + 两笔 ACCEPT + 两笔成交 + 追加单的 NEW
    REQUIRE(receptor->results.size() == 7);
    int new_count = 0;
    for (const auto& result : receptor->results)
    {
        new_count += result.status() == order_result_t::NEW ? 1 : 0;
    }
    REQUIRE(new_count == 3);
    receptor->self.reset();
}
