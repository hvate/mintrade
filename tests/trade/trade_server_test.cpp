/*
 * 2026 Hvate
 * All rights reserved.
 */

#include "config_fake.h"
#include "td_fake.h"

#include <ploutus/trade/trade_server_t.h>
#include <protobuf/order_t.pb.h>
#include <protobuf/query_t.pb.h>

#include <catch.hpp>
#include <memory>
#include <vector>

using namespace ploutus;
using namespace ploutus::trade;
using namespace ploutus::protobuf;
using namespace ploutus::i;
using namespace std;
using fake::config_t;

namespace
{

class strategy_collector_t final : public receptor_i
{
public:
    void recv(const msg_t& msg) override
    {
        if (msg.type == msg_t::ORD_STS)
        {
            results_.push_back(*static_cast<const order_result_t*>(msg.buf));
        }
    }

    const vector<order_result_t>& results() const { return results_; }

    void clear() { results_.clear(); }

private:
    vector<order_result_t> results_;
};

class recording_td_t final : public sender_i
{
public:
    uint64_t last_td_local_id() const { return last_td_local_id_; }
    uint64_t last_cancel_local_id() const { return last_cancel_local_id_; }
    bool cancel_seen() const { return cancel_seen_; }
    bool query_forwarded() const { return query_forwarded_; }
    shared_ptr<receptor_i> last_query_receptor() const { return last_query_receptor_; }

    void send(msg_t& req, shared_ptr<receptor_i> receptor) override
    {
        if (req.type == msg_t::PLC_ORD)
        {
            auto& place = *static_cast<place_order_t*>(req.buf);
            last_td_local_id_ = ++next_td_id_;
            order_result_t result;
            result.set_contract(place.contract());
            result.set_local_id(last_td_local_id_);
            result.set_status(order_result_t::NEW);
            result.set_done(false);
            result.set_target_px(place.price());
            result.set_target_vo(place.volume());
            result.set_price(place.price());
            result.set_time_condition(place.time_condition());
            result.set_remain_volume(place.volume());
            result.set_filled_volume(0);
            result.set_cancel_volume(0);
            receptor->recv(msg_t{msg_t::ORD_STS, &result});

            result.set_status(order_result_t::ACCEPT);
            receptor->recv(msg_t{msg_t::ORD_STS, &result});
            return;
        }
        if (req.type == msg_t::ABT_ORD)
        {
            cancel_seen_ = true;
            last_cancel_local_id_ = static_cast<cancel_order_t*>(req.buf)->local_id();
            return;
        }
        if (req.type == msg_t::QUE_ORD)
        {
            query_forwarded_ = true;
            last_query_receptor_ = receptor;
            return;
        }
    }

private:
    uint64_t next_td_id_ = 0;
    uint64_t last_td_local_id_ = 0;
    uint64_t last_cancel_local_id_ = 0;
    bool cancel_seen_ = false;
    bool query_forwarded_ = false;
    shared_ptr<receptor_i> last_query_receptor_;
};

static place_order_t make_order(const string& contract, int64_t volume, double price)
{
    place_order_t order;
    order.set_contract(contract);
    order.set_volume(volume);
    order.set_price(price);
    order.set_time_condition(place_order_t::IOC);
    return order;
}

} // namespace

TEST_CASE("trade_server place order maps td id to strategy id", "[trade_server]")
{
    config_t::init_conf();

    auto td = make_shared<recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto strat = make_shared<strategy_collector_t>();

    auto order = make_order("rb1705", 10, 100.0);
    msg_t msg = {msg_t::PLC_ORD, &order};
    ts->send(msg, strat);

    REQUIRE(strat->results().size() == 1);
    REQUIRE(strat->results().back().status() == order_result_t::ACCEPT);
    const auto strategy_local_id = strat->results().back().local_id();
    const uint64_t td_local_id = td->last_td_local_id();

    order_result_t fill;
    fill.set_contract("rb1705");
    fill.set_local_id(td_local_id);
    fill.set_status(order_result_t::FILLED);
    fill.set_done(true);
    fill.set_filled_volume(10);
    fill.set_remain_volume(0);
    fill.set_avg_filled_px(100.0);
    msg_t sts{msg_t::ORD_STS, &fill};
    ts->recv(sts);

    REQUIRE(strat->results().size() == 2);
    REQUIRE(strat->results().back().local_id() == strategy_local_id);
    REQUIRE(strat->results().back().status() == order_result_t::FILLED);
    REQUIRE(strat->results().back().done());
}

TEST_CASE("trade_server cancel remaps strategy local id to td local id", "[trade_server]")
{
    config_t::init_conf();

    auto td = make_shared<recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto strat = make_shared<strategy_collector_t>();

    auto order = make_order("rb1705", 5, 3200.0);
    msg_t msg = {msg_t::PLC_ORD, &order};
    ts->send(msg, strat);

    REQUIRE(strat->results().size() == 1);
    const auto strategy_local_id = strat->results().back().local_id();
    const auto td_local_id = td->last_td_local_id();
    REQUIRE(strategy_local_id != td_local_id);

    cancel_order_t cancel;
    cancel.set_local_id(strategy_local_id);
    msg_t abt = {msg_t::ABT_ORD, &cancel};
    ts->send(abt, strat);

    REQUIRE(td->cancel_seen());
    REQUIRE(td->last_cancel_local_id() == td_local_id);
}

TEST_CASE("trade_server rejects order before forwarding to td", "[trade_server]")
{
    config_t::init_conf();

    auto td = make_shared<recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto strat = make_shared<strategy_collector_t>();

    auto order = make_order("rb1705", 100, 3200.0);
    msg_t msg = {msg_t::PLC_ORD, &order};
    ts->send(msg, strat);

    REQUIRE(strat->results().size() == 1);
    REQUIRE(strat->results().back().done());
    REQUIRE(strat->results().back().reason() == order_result_t::EXCEED_MAX_POS);
    REQUIRE_FALSE(td->cancel_seen());
    REQUIRE(td->last_td_local_id() == 0);
}

TEST_CASE("trade_server forwards query to td", "[trade_server]")
{
    config_t::init_conf();

    auto td = make_shared<recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto query_rc = make_shared<strategy_collector_t>();

    query_order_t query;
    query.set_contract("rb1705");
    query.set_kind(query_order_t::POSITION);
    msg_t msg = {msg_t::QUE_ORD, &query};
    ts->send(msg, query_rc);

    REQUIRE(td->query_forwarded());
    REQUIRE(td->last_query_receptor() == query_rc);
}

TEST_CASE("trade_server ignores duplicate position and capital query results", "[trade_server]")
{
    config_t::init_conf();

    auto td = make_shared<recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);

    query_position_t position;
    position.add_info();
    msg_t pos = {msg_t::POS_STS, &position};
    ts->recv(pos);
    ts->recv(pos);

    query_customercapital_t capital;
    msg_t cap = {msg_t::CUSCAP_STS, &capital};
    ts->recv(cap);
    ts->recv(cap);
}
