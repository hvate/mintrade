/*
 * Unit tests for ploutus::console::td_console_t.
 *
 * 行情按实盘链路走：fake md → Ss（md_cacher）→ md_tap_t → handler → 控制台。
 * fake md 在订阅时同步回 ACK，tick() 同步推一笔行情，整条链路都在测试线程里跑完。
 */

#include "config_fake.h"

#include <protobuf/order_t.pb.h>
#include <protobuf/query_t.pb.h>
#include <ploutus/tools/td_console_t.h>
#include <protobuf/market_data_t.pb.h>
#include <protobuf/subscription_t.pb.h>
#include <ploutus/signal/signal_server_t.h>

#include <map>
#include <chrono>
#include <future>
#include <memory>
#include <string>
#include <vector>
#include <catch.hpp>
#include <algorithm>
#include <functional>

using namespace ploutus;
using namespace ploutus::i;
using namespace ploutus::protobuf;

using fake::config_t;
using ploutus::console::td_console_t;
using ploutus::signal::signal_server_t;

namespace
{
    // 行情源：订阅时同步回 ACK，tick() 把一笔盘口推给该合约的所有订阅者。
    class md_t final : public sender_i
    {
        public:
            const std::vector<std::string>& subscribed() const { return subscribed_; }

            void reject(const std::string& contract) { rejected_.push_back(contract); }

            void send(msg_t& req, std::shared_ptr<receptor_i> receptor) override
            {
                if (req.type != msg_t::SUB_MKT) return;

                const auto& sub = *static_cast<subscription_t*>(req.buf);
                subscribed_.push_back(sub.name());
                const bool accept = std::find(rejected_.begin(), rejected_.end(), sub.name()) == rejected_.end();
                if (accept) receptors_[sub.name()].push_back(receptor);

                subscription_result_t result;
                result.set_name(sub.name());
                result.set_is_accept(accept);
                msg_t ack = { msg_t::ACK_MKT, &result };
                receptor->recv(ack);
            }

            void tick(const std::string& contract, double bid, double ask)
            {
                market_data_t data;
                data.set_contract(contract);
                data.mutable_timestamps()->set_exchange(++exchange_time_);
                data.set_lastprice((bid + ask) / 2);
                auto* b = data.add_bid();
                b->set_price(bid);
                b->set_volume(10);
                auto* a = data.add_ask();
                a->set_price(ask);
                a->set_volume(10);
                data.set_max_price(ask + 1000);
                data.set_min_price(bid - 1000);
                msg_t pub = { msg_t::PUB_MKT, &data };
                for (auto& receptor : receptors_[contract])
                {
                    receptor->recv(pub);
                }
            }

        private:
            std::vector<std::string> subscribed_;
            std::vector<std::string> rejected_;
            std::map<std::string, std::vector<std::shared_ptr<receptor_i>>> receptors_;
            uint64_t exchange_time_ = 1000;
    };

    // 柜台：记下所有报单；持仓查询按 positions 回 POS_STS。
    class td_t final : public sender_i
    {
        public:
            struct row_t
            {
                std::string contract;
                int64_t yd = 0;
                int64_t today = 0;
                bool has_position = false;
                int64_t position = 0;
            };

            std::vector<place_order_t> placed;
            std::vector<row_t> positions;
            int position_queries = 0;
            std::function<void()> on_place;   // 每笔报单时调用（锁序探测）

            void send(msg_t& req, std::shared_ptr<receptor_i> receptor) override
            {
                if (req.type == msg_t::QUE_ORD)
                {
                    const auto& query = *static_cast<query_order_t*>(req.buf);
                    if (query.kind() != query_order_t::POSITION) return;

                    ++position_queries;
                    query_position_t result;
                    for (const auto& row : positions)
                    {
                        auto* info = result.add_info();
                        info->set_contract(row.contract);
                        info->set_ydposition(row.yd);
                        info->set_todayposition(row.today);
                        if (row.has_position) info->set_position(row.position);
                    }
                    result.set_succeed(true);
                    msg_t rsp = { msg_t::POS_STS, &result };
                    receptor->recv(rsp);
                    return;
                }

                if (req.type == msg_t::PLC_ORD)
                {
                    placed.push_back(*static_cast<place_order_t*>(req.buf));
                    if (on_place) on_place();
                }
            }
    };

    struct fixture_t
    {
        fixture_t()
        {
            config_t::init_conf();
            md = std::make_shared<md_t>();
            td = std::make_shared<td_t>();
            console = td_console_t::new_console(signal_server_t::new_signal_server(md), td);
        }

        std::shared_ptr<md_t> md;
        std::shared_ptr<td_t> td;
        std::shared_ptr<td_console_t> console;
    };

    // config_fake：rb → rb1705（ticksize 17），rb1 → rb1710（ticksize 23）
    constexpr double k_rb1705_tick = 17;
    constexpr double k_rb1710_tick = 23;
} // namespace

TEST_CASE("td_console td-only place_order forwards to td", "[exchange][td_console]")
{
    config_t::init_conf();
    auto td = std::make_shared<td_t>();
    auto console = td_console_t::new_console(td);
    console->place_order("rb1705", 3000.0, 1, place_order_t::GFD, place_order_t::OPEN, 0);
    REQUIRE(td->placed.size() == 1);
    REQUIRE(td->placed[0].contract() == "rb1705");
    REQUIRE(td->placed[0].volume() == 1);
}

TEST_CASE("td_console two instances recv independently", "[exchange][td_console]")
{
    config_t::init_conf();
    auto td1 = std::make_shared<td_t>();
    auto td2 = std::make_shared<td_t>();
    auto console1 = td_console_t::new_console(td1);
    auto console2 = td_console_t::new_console(td2);
    console1->place_order("rb1705", 3000.0, 1, place_order_t::GFD, place_order_t::OPEN, 0);
    console2->place_order("rb1710", 3010.0, 2, place_order_t::GFD, place_order_t::OPEN, 0);
    REQUIRE(td1->placed.size() == 1);
    REQUIRE(td2->placed.size() == 1);
    REQUIRE(td1->placed[0].contract() == "rb1705");
    REQUIRE(td2->placed[0].contract() == "rb1710");
}

TEST_CASE("td_console td-only console refuses calls that need Ss", "[exchange][td_console]")
{
    config_t::init_conf();
    auto td = std::make_shared<td_t>();
    td->positions.push_back({ "rb1705", 2, 0 });
    auto console = td_console_t::new_console(td);
    console->add_contract("rb1705", "t", td_console_t::ORDERHAND);
    console->place_limit_order("rb1705", 1, 3000.0, place_order_t::GFD);
    console->place_flat_order();
    console->change_position("rb1705", 1, "rb1710", -1);
    REQUIRE(td->placed.empty());
    REQUIRE(td->position_queries == 0);
}

TEST_CASE("td_console place_limit_order routes by contract", "[exchange][td_console]")
{
    fixture_t f;
    f.console->add_contract("rb1705", "t1", td_console_t::ORDERHAND);
    f.console->add_contract("rb1710", "t2", td_console_t::ORDERHAND);
    REQUIRE((f.md->subscribed() == std::vector<std::string>{ "rb1705", "rb1710" }));

    // 指定价格的单不需要行情
    f.console->place_limit_order("rb1710", 1, 3000.0, place_order_t::GFD);
    REQUIRE(f.td->placed.size() == 1);
    REQUIRE(f.td->placed[0].contract() == "rb1710");
    REQUIRE(f.td->placed[0].price() == 3000.0);

    // 重复 add_contract 不会再订阅
    f.console->add_contract("rb1705", "t3", td_console_t::LOSSWIN);
    REQUIRE(f.md->subscribed().size() == 2);
}

TEST_CASE("td_console add_contract skips contracts missing from symbol_list", "[exchange][td_console]")
{
    fixture_t f;
    f.console->add_contract("xx9999", "t", td_console_t::ORDERHAND);
    f.console->place_limit_order("xx9999", 1, 3000.0, place_order_t::GFD);
    REQUIRE(f.md->subscribed().empty());
    REQUIRE(f.td->placed.empty());
}

TEST_CASE("td_console book-priced orders wait for market data", "[exchange][td_console]")
{
    fixture_t f;
    f.console->add_contract("rb1705", "t", td_console_t::ORDERHAND);

    // ACK 到了但还没有 tick：order_handler 手里没有盘口，不能下
    f.console->smart_market_order("rb1705", 1);
    f.console->aggressive_limit_order("rb1705", -1);
    REQUIRE(f.td->placed.empty());

    f.md->tick("rb1705", 3000, 3001);
    f.console->smart_market_order("rb1705", 1);
    REQUIRE(f.td->placed.size() == 1);
    REQUIRE(f.td->placed[0].volume() == 1);
    REQUIRE(f.td->placed[0].price() == 3001 + 2 * k_rb1705_tick);
    REQUIRE(f.td->placed[0].time_condition() == place_order_t::IOC);

    // 盘口卖一价为 0：买单没有对手价
    f.md->tick("rb1705", 3000, 0);
    f.console->smart_limit_order("rb1705", 1);
    REQUIRE(f.td->placed.size() == 1);
    f.console->smart_limit_order("rb1705", -1);
    REQUIRE(f.td->placed.size() == 2);
    REQUIRE(f.td->placed[1].volume() == -1);
}

TEST_CASE("td_console losswin orders need a LOSSWIN contract", "[exchange][td_console]")
{
    fixture_t f;
    f.console->add_contract("rb1705", "t", td_console_t::ORDERHAND);
    f.md->tick("rb1705", 3000, 3001);
    f.console->place_losswin_market_order("rb1705", 1, 3100, 2900);
    f.console->place_losswin_loss_order("rb1705", 1, 3000, 2900);
    REQUIRE(f.td->placed.empty());

    f.console->add_contract("rb1710", "t", td_console_t::LOSSWIN);
    f.md->tick("rb1710", 3000, 3001);
    // 平掉已有多头 2 手：发 -2
    f.console->place_losswin_loss_order("rb1710", 2, 3000, 2900);
    REQUIRE(f.td->placed.size() == 1);
    REQUIRE(f.td->placed[0].contract() == "rb1710");
    REQUIRE(f.td->placed[0].volume() == -2);
    REQUIRE(f.td->placed[0].price() == 3000 - 2 * k_rb1710_tick);
}

TEST_CASE("td_console place_flat_order closes positions on the next tick", "[exchange][td_console]")
{
    fixture_t f;

    SECTION("long position is sold")
    {
        f.td->positions.push_back({ "rb1705", 2, 0 });
        f.console->place_flat_order();
        REQUIRE(f.td->position_queries == 1);
        REQUIRE(f.md->subscribed() == std::vector<std::string>{ "rb1705" });
        REQUIRE(f.td->placed.empty());

        f.md->tick("rb1705", 3000, 3001);
        REQUIRE(f.td->placed.size() == 1);
        REQUIRE(f.td->placed[0].contract() == "rb1705");
        REQUIRE(f.td->placed[0].volume() == -2);
        REQUIRE(f.td->placed[0].price() == 3000 - 2 * k_rb1705_tick);

        // 只发一次
        f.md->tick("rb1705", 3000, 3001);
        REQUIRE(f.td->placed.size() == 1);
    }

    SECTION("short position is bought")
    {
        f.td->positions.push_back({ "rb1710", 0, -3 });
        f.console->place_flat_order();
        f.md->tick("rb1710", 3000, 3001);
        REQUIRE(f.td->placed.size() == 1);
        REQUIRE(f.td->placed[0].volume() == 3);
        REQUIRE(f.td->placed[0].price() == 3001 + 2 * k_rb1710_tick);
    }

    SECTION("Position wins over the static YdPosition")
    {
        // 昨仓 3 手今天已平掉 2 手：CTP 的 YdPosition 仍是 3，Position 才是剩下的 1
        f.td->positions.push_back({ "rb1705", 3, 0, true, 1 });
        f.console->place_flat_order();
        f.md->tick("rb1705", 3000, 3001);
        REQUIRE(f.td->placed.size() == 1);
        REQUIRE(f.td->placed[0].volume() == -1);
    }

    SECTION("rows of one side are summed")
    {
        // 上期所今仓、昨仓分两行
        f.td->positions.push_back({ "rb1705", 2, 0, true, 2 });
        f.td->positions.push_back({ "rb1705", 0, 1, true, 1 });
        f.console->place_flat_order();
        f.md->tick("rb1705", 3000, 3001);
        REQUIRE(f.td->placed.size() == 1);
        REQUIRE(f.td->placed[0].volume() == -3);
    }

    SECTION("locked position closes both sides, one per tick")
    {
        f.td->positions.push_back({ "rb1705", 2, 0 });
        f.td->positions.push_back({ "rb1705", -3, 0 });
        f.console->place_flat_order();
        f.md->tick("rb1705", 3000, 3001);
        REQUIRE(f.td->placed.size() == 1);
        REQUIRE(f.td->placed[0].volume() == -2);
        f.md->tick("rb1705", 3000, 3001);
        REQUIRE(f.td->placed.size() == 2);
        REQUIRE(f.td->placed[1].volume() == 3);
    }

    SECTION("contracts flatten on their own ticks")
    {
        f.td->positions.push_back({ "rb1705", 1, 0 });
        f.td->positions.push_back({ "rb1710", -1, 0 });
        f.console->place_flat_order();
        f.md->tick("rb1710", 3000, 3001);
        REQUIRE(f.td->placed.size() == 1);
        REQUIRE(f.td->placed[0].contract() == "rb1710");
        f.md->tick("rb1705", 3000, 3001);
        REQUIRE(f.td->placed.size() == 2);
        REQUIRE(f.td->placed[1].contract() == "rb1705");
    }

    SECTION("a contract added as ORDERHAND is skipped")
    {
        f.console->add_contract("rb1705", "t", td_console_t::ORDERHAND);
        f.td->positions.push_back({ "rb1705", 2, 0 });
        f.console->place_flat_order();
        f.md->tick("rb1705", 3000, 3001);
        REQUIRE(f.td->placed.empty());
    }

    SECTION("rejected market data subscription queues nothing")
    {
        f.md->reject("rb1705");
        f.td->positions.push_back({ "rb1705", 2, 0 });
        f.console->place_flat_order();
        f.md->tick("rb1705", 3000, 3001);
        REQUIRE(f.td->placed.empty());
    }
}

TEST_CASE("td_console place_flat_order only uses the position query it sent", "[exchange][td_console]")
{
    fixture_t f;
    f.td->positions.push_back({ "rb1705", 2, 0 });
    f.console->place_flat_order();
    f.md->tick("rb1705", 3000, 3001);
    REQUIRE(f.td->placed.size() == 1);

    // 手工查持仓：结果只打日志，不会再平一次
    f.console->query_order("", query_order_t::POSITION);
    REQUIRE(f.td->position_queries == 2);
    f.md->tick("rb1705", 3000, 3001);
    REQUIRE(f.td->placed.size() == 1);

    // 再次一键平仓：重新查、重新平
    f.console->place_flat_order();
    REQUIRE(f.td->position_queries == 3);
    f.md->tick("rb1705", 3000, 3001);
    REQUIRE(f.td->placed.size() == 2);
    REQUIRE(f.td->placed[1].volume() == -2);
}

TEST_CASE("td_console change_position sends each leg on its own market data", "[exchange][td_console]")
{
    fixture_t f;
    f.console->change_position("rb1705", 1, "rb1710", -1);
    REQUIRE((f.md->subscribed() == std::vector<std::string>{ "rb1705", "rb1710" }));
    REQUIRE(f.td->placed.empty());

    f.md->tick("rb1705", 3000, 3001);
    REQUIRE(f.td->placed.size() == 1);
    REQUIRE(f.td->placed[0].contract() == "rb1705");
    REQUIRE(f.td->placed[0].volume() == 1);

    f.md->tick("rb1710", 3100, 3101);
    REQUIRE(f.td->placed.size() == 2);
    REQUIRE(f.td->placed[1].contract() == "rb1710");
    REQUIRE(f.td->placed[1].volume() == -1);

    f.md->tick("rb1705", 3000, 3001);
    f.md->tick("rb1710", 3100, 3101);
    REQUIRE(f.td->placed.size() == 2);
}

TEST_CASE("td_console place_flat_order drops change legs not sent yet", "[exchange][td_console]")
{
    fixture_t f;
    f.console->change_position("rb1705", 1, "rb1710", -1);
    f.console->place_flat_order();   // 没有持仓
    f.md->tick("rb1705", 3000, 3001);
    f.md->tick("rb1710", 3100, 3101);
    REQUIRE(f.td->placed.empty());
}

TEST_CASE("td_console does not hold its lock while sending orders", "[exchange][td_console]")
{
    fixture_t f;
    std::vector<std::future<void>> probes;
    int held = 0;
    // 报单时从另一个线程调一个要拿控制台锁的接口（重复 add_contract 只加锁查表就返回）。
    // 拿不到说明发单线程还持着锁：真实柜台在自己的锁里回调 ORD_STS，就会形成锁序环
    f.td->on_place = [&]
    {
        auto console = f.console;
        auto done = std::async(std::launch::async, [console] { console->add_contract("rb1705", "probe", td_console_t::LOSSWIN); });
        if (done.wait_for(std::chrono::seconds(2)) != std::future_status::ready) ++held;
        probes.push_back(std::move(done));
    };

    f.console->add_contract("rb1705", "t", td_console_t::LOSSWIN);
    f.md->tick("rb1705", 3000, 3001);
    f.console->smart_market_order("rb1705", 1);                    // 调用方线程
    f.console->place_losswin_market_order("rb1705", -1, 2900, 3100);

    f.td->positions.push_back({ "rb1705", 2, 0 });
    f.console->place_flat_order();
    f.md->tick("rb1705", 3000, 3001);                              // 行情线程

    REQUIRE(held == 0);
    REQUIRE(f.td->placed.size() == 3);
}
