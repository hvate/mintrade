/*
 * Unit tests for ploutus::console::td_console_t.
 */

#include "md/md_fake.h"
#include "config_fake.h"

#include <protobuf/order_t.pb.h>
#include <types/market_data_t.h>
#include <console/td_console_t.h>
#include <protobuf/subscription_t.pb.h>
#include <ploutus/signal/signal_server_t.h>

#include <memory>
#include <vector>
#include <catch.hpp>
#include <algorithm>

using namespace ploutus;
using namespace ploutus::i;
using namespace ploutus::protobuf;

using fake::config_t;
using ploutus::console::td_console_t;
using ploutus::signal::signal_server_t;

namespace
{
    class recording_md_t final : public sender_i
    {
        public:
            const vector<string>& subscribed() const { return subscribed_; }

            void send(msg_t& req, shared_ptr<receptor_i> receptor) override
            {
                (void)receptor;
                if (req.type == msg_t::SUB_MKT)
                {
                    auto& sub = *static_cast<subscription_t*>(req.buf);
                    subscribed_.push_back(sub.name());
                }
            }

        private:
            vector<string> subscribed_;
    };

    // 订阅后立即回 ACK_MKT，供需要行情才能下单的路径（losswin）使用
    class md_with_ack_t final : public sender_i
    {
        public:
            void send(msg_t& req, shared_ptr<receptor_i> receptor) override
            {
                if (req.type != msg_t::SUB_MKT)
                {
                    return;
                }

                auto& sub = *static_cast<subscription_t*>(req.buf);
                subscription_result_t result;
                result.set_name(sub.name());
                result.set_is_accept(true);
                receptor->recv(msg_t{msg_t::ACK_MKT, &result});
            }
    };

    class recording_td_t final : public sender_i
    {
        public:
            const vector<string>& place_contracts() const { return place_contracts_; }
            bool pos_query_seen() const { return pos_query_count_ > 0; }
            int pos_query_count() const { return pos_query_count_; }

            void send(msg_t& req, shared_ptr<receptor_i> receptor) override
            {
                if (req.type == msg_t::QUE_ORD)
                {
                    auto& query = *static_cast<query_order_t*>(req.buf);
                    if (query.kind() == query_order_t::POSITION)
                    {
                        pos_query_count_++;
                        query_position_t pos;
                        auto* info = pos.add_info();
                        info->set_contract("rb1705");
                        info->set_ydposition(2);
                        info->set_todayposition(0);
                        receptor->recv(msg_t{msg_t::POS_STS, &pos});
                    }
                    return;
                }

                if (req.type == msg_t::PLC_ORD)
                {
                    auto& place = *static_cast<place_order_t*>(req.buf);
                    place_contracts_.push_back(place.contract());
                }
            }

        private:
            vector<string> place_contracts_;
            int pos_query_count_{0};
    };

} // namespace

TEST_CASE("td_console td-only place_order forwards to td", "[exchange][td_console]")
{
    config_t::init_conf();
    auto td = make_shared<recording_td_t>();
    auto console = td_console_t::new_console(td);
    console->place_order("rb1705", 3000.0, 1, place_order_t::GFD, place_order_t::OPEN, 0);
    REQUIRE(td->place_contracts().size() == 1);
    REQUIRE(td->place_contracts()[0] == "rb1705");
}

TEST_CASE("td_console change_position subscribes both contracts", "[exchange][td_console]")
{
    config_t::init_conf();
    auto md = make_shared<recording_md_t>();
    auto ss = signal_server_t::new_signal_server(md);
    auto td = make_shared<recording_td_t>();
    auto console = td_console_t::new_console(ss, td);
    console->change_position("rb1705", 1, "rb1710", -1);
    REQUIRE(md->subscribed().size() == 2);
    REQUIRE(count(md->subscribed().begin(), md->subscribed().end(), "rb1705") == 1);
    REQUIRE(count(md->subscribed().begin(), md->subscribed().end(), "rb1710") == 1);
}

TEST_CASE("td_console place_limit_order routes by contract", "[exchange][td_console]")
{
    config_t::init_conf();
    auto md = make_shared<recording_md_t>();
    auto ss = signal_server_t::new_signal_server(md);
    auto td = make_shared<recording_td_t>();
    auto console = td_console_t::new_console(ss, td);
    console->add_contract("rb1705", "t1", td_console_t::ORDERHAND);
    console->add_contract("rb1710", "t2", td_console_t::ORDERHAND);
    console->place_limit_order("rb1710", 1, 3000.0, place_order_t::GFD);
    REQUIRE(td->place_contracts().size() == 1);
    REQUIRE(td->place_contracts()[0] == "rb1710");
}

TEST_CASE("td_console place_flat_order uses ydposition in POS_STS", "[exchange][td_console]")
{
    config_t::init_conf();
    auto md = make_shared<recording_md_t>();
    auto ss = signal_server_t::new_signal_server(md);
    auto td = make_shared<recording_td_t>();
    auto console = td_console_t::new_console(ss, td);
    console->place_flat_order();
    REQUIRE(td->pos_query_seen());
    REQUIRE(md->subscribed().size() == 1);
    REQUIRE(md->subscribed()[0] == "rb1705");
}

TEST_CASE("td_console PUB_MKT change uses cached ACK after buf invalidated", "[exchange][td_console]")
{
    config_t::init_conf();
    auto md = make_shared<md_with_ack_t>();
    auto ss = signal_server_t::new_signal_server(md);
    auto td = make_shared<recording_td_t>();
    auto console = td_console_t::new_console(ss, td);
    console->change_position("rb1705", 1, "rb1710", -1);
    {
        ploutus::types::market_data_t ack_left;
        ack_left.contract = "rb1705";
        ack_left.is_accept = true;
        ack_left.max_price = 3100.0;
        ack_left.min_price = 2900.0;
        console->recv(msg_t{msg_t::ACK_MKT, &ack_left});
        ploutus::types::market_data_t ack_right;
        ack_right.contract = "rb1710";
        ack_right.is_accept = true;
        ack_right.max_price = 3200.0;
        ack_right.min_price = 3000.0;
        console->recv(msg_t{msg_t::ACK_MKT, &ack_right});
    }
    console->recv(msg_t{msg_t::PUB_MKT, nullptr});
    REQUIRE(td->place_contracts().size() == 2);
}

TEST_CASE("td_console repeat place_flat_order resets flat state", "[exchange][td_console]")
{
    config_t::init_conf();
    auto md = make_shared<md_with_ack_t>();
    auto ss = signal_server_t::new_signal_server(md);
    auto td = make_shared<recording_td_t>();
    auto console = td_console_t::new_console(ss, td);
    console->place_flat_order();
    REQUIRE(td->pos_query_count() == 1);
    ploutus::types::market_data_t ack;
    ack.contract = "rb1705";
    ack.is_accept = true;
    ack.max_price = 3100.0;
    ack.min_price = 2900.0;
    console->recv(msg_t{msg_t::ACK_MKT, &ack});
    console->recv(msg_t{msg_t::PUB_MKT, nullptr});
    REQUIRE(td->place_contracts().size() == 1);
    console->place_flat_order();
    REQUIRE(td->pos_query_count() == 2);
    console->recv(msg_t{msg_t::PUB_MKT, nullptr});
    REQUIRE(td->place_contracts().size() == 2);
}

TEST_CASE("td_console two instances recv independently", "[exchange][td_console]")
{
    config_t::init_conf();
    auto td1 = make_shared<recording_td_t>();
    auto td2 = make_shared<recording_td_t>();
    auto console1 = td_console_t::new_console(td1);
    auto console2 = td_console_t::new_console(td2);
    console1->place_order("rb1705", 3000.0, 1, place_order_t::GFD, place_order_t::OPEN, 0);
    console2->place_order("rb1710", 3010.0, 2, place_order_t::GFD, place_order_t::OPEN, 0);
    REQUIRE(td1->place_contracts().size() == 1);
    REQUIRE(td2->place_contracts().size() == 1);
    REQUIRE(td1->place_contracts()[0] == "rb1705");
    REQUIRE(td2->place_contracts()[0] == "rb1710");
}
