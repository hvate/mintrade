/*
 * 2026 Hvate
 * All rights reserved.
 *
 * md_cacher_t：Ss 给每个本地 SUB_SYM 订阅者建的行情缓冲。
 * 新 tick 档位比上一条少时（如主备切到档位更少的行情源），多出的档位要清回默认值（价 0、量 0），
 * 不能留上一条 tick 的旧盘口。
 */

#include "signal/cacher_t.h"
#include "types/market_data_t.h"
#include "protobuf/market_data_t.pb.h"
#include "protobuf/subscription_t.pb.h"

#include <cstdint>
#include <memory>
#include <catch.hpp>

using ploutus::i::receptor_i;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::subscription_result_t;
using ploutus::signal::md_cacher_t;
using ploutus::types::market_snapshot_t;

namespace
{
    // 记下 ACK_MKT 给出的行情缓冲。
    class md_holder_t final : public receptor_i
    {
        public:
            void recv(const msg_t& msg) override
            {
                if (msg.type == msg_t::ACK_MKT) md = static_cast<ploutus::types::market_data_t*>(msg.buf);
            }

            ploutus::types::market_data_t* md = nullptr;
    };

    // 第 k 条 tick：买卖各 depth 档，价格 / 数量能反推出 k 和档位。
    ploutus::protobuf::market_data_t make_tick(uint64_t k, int bid_depth, int ask_depth)
    {
        ploutus::protobuf::market_data_t md;
        md.set_contract("rb1705");
        md.mutable_timestamps()->set_exchange(k);
        md.mutable_timestamps()->set_dataserver(k);
        md.set_lastprice(3000.0 + double(k));
        for (int i = 0; i < bid_depth; ++i)
        {
            auto bid = md.add_bid();
            bid->set_price(3000.0 + double(k) - double(i));
            bid->set_volume(int64_t(k * 10 + uint64_t(i) + 1));
        }

        for (int i = 0; i < ask_depth; ++i)
        {
            auto ask = md.add_ask();
            ask->set_price(3001.0 + double(k) + double(i));
            ask->set_volume(int64_t(k * 100 + uint64_t(i) + 1));
        }
        return md;
    }

    void publish(md_cacher_t& cacher, const ploutus::protobuf::market_data_t& tick)
    {
        msg_t pub = { msg_t::PUB_MKT, const_cast<ploutus::protobuf::market_data_t*>(&tick) };
        cacher.recv(pub);
    }
}

TEST_CASE("md_cacher clears levels the new tick no longer has", "[md_cacher]")
{
    auto holder = std::make_shared<md_holder_t>();
    md_cacher_t cacher(holder, nullptr);

    subscription_result_t result;
    result.set_name("rb1705");
    result.set_is_accept(true);
    msg_t ack = { msg_t::ACK_MKT, &result };
    cacher.recv(ack);
    REQUIRE(holder->md != nullptr);

    publish(cacher, make_tick(1, 5, 5));
    auto five = holder->md->snapshot();
    CHECK(five.bid[4].price == 2997.0);
    CHECK(five.bid[4].volume == 15);
    CHECK(five.ask[4].price == 3006.0);
    CHECK(five.ask[4].volume == 105);

    SECTION("five levels then one level: levels 2-5 go back to empty")
    {
        publish(cacher, make_tick(2, 1, 1));
        auto one = holder->md->snapshot();
        CHECK(one.timestamps.exchange == 2);
        CHECK(one.bid[0].price == 3002.0);
        CHECK(one.bid[0].volume == 21);
        CHECK(one.ask[0].price == 3003.0);
        CHECK(one.ask[0].volume == 201);
        for (size_t i = 1; i < market_snapshot_t::k_depth; ++i)
        {
            CAPTURE(i);
            CHECK(one.bid[i].price == 0.0);
            CHECK(one.bid[i].volume == 0);
            CHECK(one.ask[i].price == 0.0);
            CHECK(one.ask[i].volume == 0);
        }
    }

    SECTION("a side missing from the tick is emptied, the other side is kept")
    {
        publish(cacher, make_tick(2, 3, 0));
        auto no_ask = holder->md->snapshot();
        CHECK(no_ask.bid[2].price == 3000.0);
        CHECK(no_ask.bid[3].price == 0.0);
        CHECK(no_ask.bid[3].volume == 0);
        for (size_t i = 0; i < market_snapshot_t::k_depth; ++i)
        {
            CAPTURE(i);
            CHECK(no_ask.ask[i].price == 0.0);
            CHECK(no_ask.ask[i].volume == 0);
        }

        // 档位恢复后照常写入
        publish(cacher, make_tick(3, 5, 5));
        auto back = holder->md->snapshot();
        CHECK(back.ask[0].price == 3004.0);
        CHECK(back.ask[4].price == 3008.0);
        CHECK(back.bid[4].price == 2999.0);
    }
}
