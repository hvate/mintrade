/*
 * Unit tests for ploutus::trade::trade_server_t.
 */

#include <catch.hpp>
#include "td_fake.h"
#include "config_fake.h"

#include <protobuf/order_t.pb.h>
#include <protobuf/query_t.pb.h>
#include <ploutus/trade/trade_server_t.h>
#include <ploutus/pricer/strategy/order_handler_t.h>

#include <cmath>
#include <memory>
#include <vector>

using namespace std;
using fake::config_t;
using namespace ploutus;
using namespace ploutus::i;
using namespace ploutus::trade;
using namespace ploutus::protobuf;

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
            bool ext_abt_seen() const { return ext_abt_seen_; }
            const string& last_ext_abt_exchange_id() const { return last_ext_abt_exchange_id_; }
            uint64_t last_ext_abt_local_id() const { return last_ext_abt_local_id_; }
            shared_ptr<receptor_i> last_ext_abt_receptor() const { return last_ext_abt_receptor_; }
            bool query_forwarded() const { return query_forwarded_; }
            shared_ptr<receptor_i> last_query_receptor() const { return last_query_receptor_; }
            const vector<query_order_t::type_t>& query_kinds() const { return query_kinds_; }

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
                    result.set_direction(place.direction());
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

                if (req.type == msg_t::EXT_ABT)
                {
                    ext_abt_seen_ = true;
                    auto* cancel = static_cast<cancel_order_t*>(req.buf);
                    last_ext_abt_exchange_id_ = cancel->exchange_id();
                    last_ext_abt_local_id_ = cancel->local_id();
                    last_ext_abt_receptor_ = receptor;
                    return;
                }

                if (req.type == msg_t::QUE_ORD)
                {
                    query_forwarded_ = true;
                    last_query_receptor_ = receptor;
                    query_kinds_.push_back(static_cast<query_order_t*>(req.buf)->kind());
                    return;
                }
            }

        private:
            uint64_t next_td_id_ = 0;
            uint64_t last_td_local_id_ = 0;
            uint64_t last_cancel_local_id_ = 0;
            bool cancel_seen_ = false;
            bool ext_abt_seen_ = false;
            string last_ext_abt_exchange_id_;
            uint64_t last_ext_abt_local_id_ = 0;
            shared_ptr<receptor_i> last_ext_abt_receptor_;
            bool query_forwarded_ = false;
            shared_ptr<receptor_i> last_query_receptor_;
            vector<query_order_t::type_t> query_kinds_;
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

    static order_result_t make_fill(const uint64_t td_id, const string& contract,
        const int64_t volume, const double price, const place_order_t::direction_t direction)
    {
        order_result_t fill;
        fill.set_contract(contract);
        fill.set_local_id(td_id);
        fill.set_status(order_result_t::FILLED);
        fill.set_done(true);
        fill.set_direction(direction);
        fill.set_time_condition(place_order_t::IOC);
        fill.set_price(price);
        fill.set_volume(volume);
        fill.set_filled_volume(volume);
        fill.set_cancel_volume(0);
        fill.set_remain_volume(0);
        fill.set_target_px(price);
        fill.set_target_vo(volume);
        fill.set_avg_filled_px(price);
        return fill;
    }

    class batch_recording_td_t final : public sender_i
    {
        public:
            const vector<uint64_t>& td_local_ids() const { return td_local_ids_; }
            uint64_t nested_strategy_local_id() const { return nested_strategy_local_id_; }
            uint64_t nested_td_local_id() const { return nested_td_local_id_; }

            void enable_nested_plc_on_first_batch_new(
                const shared_ptr<trade_server_t>& ts,
                const shared_ptr<strategy_collector_t>& strat)
            {
                nested_plc_ = true;
                ts_ = ts;
                strat_ = strat;
            }

            void send(msg_t& req, shared_ptr<receptor_i> receptor) override
            {
                if (req.type == msg_t::PLC_ORD)
                {
                    auto& place = *static_cast<place_order_t*>(req.buf);
                    const uint64_t td_id = ++next_td_id_;
                    if (nested_plc_ && nested_td_local_id_ == 0)
                    {
                        nested_td_local_id_ = td_id;
                    }

                    emit_new_accept(td_id, place, receptor);
                    return;
                }

                if (req.type == msg_t::BAT_PLC_ORD)
                {
                    auto& batch = *static_cast<batch_place_order_t*>(req.buf);
                    td_local_ids_.clear();

                    for (int i = 0; i < batch.order_list_size(); ++i)
                    {
                        auto& place = *batch.mutable_order_list(i);
                        const uint64_t td_id = ++next_td_id_;
                        td_local_ids_.push_back(td_id);
                        emit_new_accept(td_id, place, receptor);

                        if (nested_plc_ && i == 0 && ts_ && strat_)
                        {
                            auto nested = make_order("rb1705", 3, 101.0);
                            msg_t nested_msg = {msg_t::PLC_ORD, &nested};
                            ts_->send(nested_msg, strat_);
                            if (!strat_->results().empty())
                            {
                                nested_strategy_local_id_ = strat_->results().back().local_id();
                            }
                        }
                    }

                    return;
                }

                if (req.type == msg_t::ABT_ORD)
                {
                    cancel_seen_ = true;
                    last_cancel_local_id_ = static_cast<cancel_order_t*>(req.buf)->local_id();
                }
            }

        private:
            static void emit_new_accept(
                const uint64_t td_id,
                const place_order_t& place,
                const shared_ptr<receptor_i>& receptor)
            {
                order_result_t result;
                result.set_contract(place.contract());
                result.set_local_id(td_id);
                result.set_status(order_result_t::NEW);
                result.set_done(false);
                result.set_target_px(place.price());
                result.set_target_vo(place.volume());
                result.set_price(place.price());
                result.set_direction(place.direction());
                result.set_time_condition(place.time_condition());
                result.set_remain_volume(place.volume());
                result.set_filled_volume(0);
                result.set_cancel_volume(0);
                receptor->recv(msg_t{msg_t::ORD_STS, &result});

                result.set_status(order_result_t::ACCEPT);
                receptor->recv(msg_t{msg_t::ORD_STS, &result});
            }

            uint64_t next_td_id_ = 0;
            vector<uint64_t> td_local_ids_;
            bool nested_plc_ = false;
            bool cancel_seen_ = false;
            uint64_t last_cancel_local_id_ = 0;
            uint64_t nested_strategy_local_id_ = 0;
            uint64_t nested_td_local_id_ = 0;
            shared_ptr<trade_server_t> ts_;
            shared_ptr<strategy_collector_t> strat_;
    };

    static batch_place_order_t make_batch(const vector<place_order_t>& orders)
    {
        batch_place_order_t batch;
        for (const auto& order : orders)
        {
            *batch.add_order_list() = order;
        }

        batch.set_order_count(batch.order_list_size());
        return batch;
    }

} // namespace

TEST_CASE("trade_server place order maps td id to strategy id", "[trade][trade_server]")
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

TEST_CASE("trade_server cancel remaps strategy local id to td local id", "[trade][trade_server]")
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

TEST_CASE("trade_server rejects order before forwarding to td", "[trade][trade_server]")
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
    REQUIRE(strat->results().back().status() == order_result_t::REJECT);
    REQUIRE(strat->results().back().reason() == order_result_t::EXCEED_MAX_POS);
    REQUIRE_FALSE(td->cancel_seen());
    REQUIRE(td->last_td_local_id() == 0);

    const auto rejected_local_id = strat->results().back().local_id();
    REQUIRE_FALSE(ts->has_receptor_for_test(rejected_local_id));

    auto ok_order = make_order("rb1705", 10, 3200.0);
    msg_t ok_msg = {msg_t::PLC_ORD, &ok_order};
    ts->send(ok_msg, strat);

    REQUIRE(strat->results().size() == 2);
    REQUIRE(strat->results().back().status() == order_result_t::ACCEPT);
    const auto success_local_id = strat->results().back().local_id();
    REQUIRE(success_local_id != rejected_local_id);
    REQUIRE(ts->has_receptor_for_test(success_local_id));

    order_result_t fill;
    fill.set_contract("rb1705");
    fill.set_local_id(td->last_td_local_id());
    fill.set_status(order_result_t::FILLED);
    fill.set_done(true);
    fill.set_filled_volume(10);
    fill.set_remain_volume(0);
    fill.set_avg_filled_px(3200.0);
    ts->recv(msg_t{msg_t::ORD_STS, &fill});

    REQUIRE(strat->results().size() == 3);
    REQUIRE(strat->results().back().local_id() == success_local_id);
    REQUIRE(strat->results().back().status() == order_result_t::FILLED);
    REQUIRE_FALSE(ts->has_receptor_for_test(success_local_id));
}

TEST_CASE("trade_server batch partial reject does not orphan rejected receptors", "[trade][trade_server]")
{
    config_t::init_conf();
    auto td = make_shared<batch_recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto strat = make_shared<strategy_collector_t>();

    auto batch = make_batch({
        make_order("rb1705", 100, 100.0),
        make_order("rb1705", 5, 101.0),
    });
    msg_t msg = {msg_t::BAT_PLC_ORD, &batch};
    ts->send(msg, strat);

    REQUIRE(strat->results().size() == 2);
    REQUIRE(strat->results()[0].status() == order_result_t::REJECT);
    REQUIRE(strat->results()[0].reason() == order_result_t::EXCEED_MAX_POS);
    REQUIRE(strat->results()[0].done());
    REQUIRE(strat->results()[1].status() == order_result_t::ACCEPT);
    const auto rejected_local_id = strat->results()[0].local_id();
    const auto accepted_local_id = strat->results()[1].local_id();
    REQUIRE_FALSE(ts->has_receptor_for_test(rejected_local_id));
    REQUIRE(ts->has_receptor_for_test(accepted_local_id));
    REQUIRE(td->td_local_ids().size() == 1);

    order_result_t fill;
    fill.set_contract("rb1705");
    fill.set_local_id(td->td_local_ids()[0]);
    fill.set_status(order_result_t::FILLED);
    fill.set_done(true);
    fill.set_filled_volume(5);
    fill.set_remain_volume(0);
    fill.set_avg_filled_px(101.0);
    ts->recv(msg_t{msg_t::ORD_STS, &fill});

    REQUIRE(strat->results().size() == 3);
    REQUIRE(strat->results().back().local_id() == accepted_local_id);
    REQUIRE(strat->results().back().status() == order_result_t::FILLED);
    REQUIRE_FALSE(ts->has_receptor_for_test(accepted_local_id));
}

TEST_CASE("trade_server rejects cancel for unmapped strategy local id", "[trade][trade_server]")
{
    config_t::init_conf();
    auto td = make_shared<recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto strat = make_shared<strategy_collector_t>();

    cancel_order_t cancel;
    cancel.set_local_id(999999);
    msg_t abt = {msg_t::ABT_ORD, &cancel};
    ts->send(abt, strat);

    REQUIRE_FALSE(td->cancel_seen());
    REQUIRE(strat->results().size() == 1);
    REQUIRE(strat->results().back().local_id() == 999999);
    REQUIRE(strat->results().back().status() == order_result_t::REJECT);
    REQUIRE(strat->results().back().done());
}

TEST_CASE("trade_server EXT_ABT forwards cancel by exchange_id to td", "[trade][trade_server]")
{
    config_t::init_conf();
    auto td = make_shared<recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto strat = make_shared<strategy_collector_t>();

    cancel_order_t cancel;
    cancel.set_local_id(static_cast<uint64_t>(-1));
    cancel.set_exchange_id("EX123456");
    msg_t ext_abt = {msg_t::EXT_ABT, &cancel};
    ts->send(ext_abt, strat);

    REQUIRE(td->ext_abt_seen());
    REQUIRE_FALSE(td->cancel_seen());
    REQUIRE(td->last_ext_abt_exchange_id() == "EX123456");
    REQUIRE(td->last_ext_abt_local_id() == static_cast<uint64_t>(-1));
    REQUIRE(strat->results().empty());
}

TEST_CASE("trade_server EXT_ABT does not remap local id when mapping exists", "[trade][trade_server]")
{
    config_t::init_conf();
    auto td = make_shared<recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto strat = make_shared<strategy_collector_t>();

    auto order = make_order("rb1705", 5, 3200.0);
    msg_t plc = {msg_t::PLC_ORD, &order};
    ts->send(plc, strat);

    REQUIRE(strat->results().size() == 1);
    const auto strategy_local_id = strat->results().back().local_id();
    const auto td_local_id = td->last_td_local_id();
    REQUIRE(strategy_local_id != td_local_id);

    cancel_order_t cancel;
    cancel.set_local_id(strategy_local_id);
    cancel.set_exchange_id("EX789");
    msg_t ext_abt = {msg_t::EXT_ABT, &cancel};
    ts->send(ext_abt, strat);

    REQUIRE(td->ext_abt_seen());
    REQUIRE_FALSE(td->cancel_seen());
    REQUIRE(td->last_ext_abt_local_id() == strategy_local_id);
    REQUIRE(td->last_ext_abt_local_id() != td_local_id);
    REQUIRE(td->last_ext_abt_exchange_id() == "EX789");
    REQUIRE(strat->results().size() == 1);
}

TEST_CASE("trade_server EXT_ABT forwards without id mapping and passes caller receptor", "[trade][trade_server]")
{
    config_t::init_conf();
    auto td = make_shared<recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto strat = make_shared<strategy_collector_t>();

    cancel_order_t cancel;
    cancel.set_local_id(888888);
    cancel.set_exchange_id("EX_UNMAPPED");
    msg_t ext_abt = {msg_t::EXT_ABT, &cancel};
    ts->send(ext_abt, strat);

    REQUIRE(td->ext_abt_seen());
    REQUIRE_FALSE(td->cancel_seen());
    REQUIRE(td->last_ext_abt_exchange_id() == "EX_UNMAPPED");
    REQUIRE(td->last_ext_abt_local_id() == 888888);
    REQUIRE(td->last_ext_abt_receptor() == strat);
    REQUIRE(strat->results().empty());
}

TEST_CASE("trade_server forwards query to td", "[trade][trade_server]")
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

TEST_CASE("trade_server ignores duplicate position and capital query results", "[trade][trade_server]")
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

TEST_CASE("trade_server batch place maps td ids to strategy ids in order", "[trade][trade_server]")
{
    config_t::init_conf();
    auto td = make_shared<batch_recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto strat = make_shared<strategy_collector_t>();

    auto batch = make_batch({
        make_order("rb1705", 5, 100.0),
        make_order("rb1705", 6, 101.0),
    });
    msg_t msg = {msg_t::BAT_PLC_ORD, &batch};
    ts->send(msg, strat);

    REQUIRE(strat->results().size() == 2);
    REQUIRE(strat->results()[0].status() == order_result_t::ACCEPT);
    REQUIRE(strat->results()[1].status() == order_result_t::ACCEPT);
    const auto first_strategy_id = strat->results()[0].local_id();
    const auto second_strategy_id = strat->results()[1].local_id();
    REQUIRE(td->td_local_ids().size() == 2);

    order_result_t first_fill;
    first_fill.set_contract("rb1705");
    first_fill.set_local_id(td->td_local_ids()[0]);
    first_fill.set_status(order_result_t::FILLED);
    first_fill.set_done(true);
    first_fill.set_filled_volume(5);
    first_fill.set_remain_volume(0);
    first_fill.set_avg_filled_px(100.0);
    ts->recv(msg_t{msg_t::ORD_STS, &first_fill});

    order_result_t second_fill;
    second_fill.set_contract("rb1705");
    second_fill.set_local_id(td->td_local_ids()[1]);
    second_fill.set_status(order_result_t::FILLED);
    second_fill.set_done(true);
    second_fill.set_filled_volume(6);
    second_fill.set_remain_volume(0);
    second_fill.set_avg_filled_px(101.0);
    ts->recv(msg_t{msg_t::ORD_STS, &second_fill});

    REQUIRE(strat->results().size() == 4);
    REQUIRE(strat->results()[2].local_id() == first_strategy_id);
    REQUIRE(strat->results()[2].status() == order_result_t::FILLED);
    REQUIRE(strat->results()[3].local_id() == second_strategy_id);
    REQUIRE(strat->results()[3].status() == order_result_t::FILLED);
}

TEST_CASE("trade_server batch place supports nested single place during batch send", "[trade][trade_server]")
{
    config_t::init_conf();
    auto td = make_shared<batch_recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto strat = make_shared<strategy_collector_t>();
    td->enable_nested_plc_on_first_batch_new(ts, strat);

    auto batch = make_batch({
        make_order("rb1705", 5, 100.0),
        make_order("rb1705", 6, 101.0),
    });
    msg_t msg = {msg_t::BAT_PLC_ORD, &batch};
    ts->send(msg, strat);

    REQUIRE(strat->results().size() == 3);
    REQUIRE(strat->results()[0].status() == order_result_t::ACCEPT);
    REQUIRE(strat->results()[1].status() == order_result_t::ACCEPT);
    REQUIRE(strat->results()[2].status() == order_result_t::ACCEPT);
    const auto nested_strategy_id = td->nested_strategy_local_id();
    const auto nested_td_id = td->nested_td_local_id();
    REQUIRE(nested_strategy_id != 0);
    REQUIRE(nested_td_id != 0);

    order_result_t nested_fill;
    nested_fill.set_contract("rb1705");
    nested_fill.set_local_id(nested_td_id);
    nested_fill.set_status(order_result_t::FILLED);
    nested_fill.set_done(true);
    nested_fill.set_filled_volume(3);
    nested_fill.set_remain_volume(0);
    nested_fill.set_avg_filled_px(101.0);
    ts->recv(msg_t{msg_t::ORD_STS, &nested_fill});

    REQUIRE(strat->results().back().local_id() == nested_strategy_id);
    REQUIRE(strat->results().back().status() == order_result_t::FILLED);
}

TEST_CASE("trade_server POS_STS does not double conf position", "[trade][trade_server]")
{
    config_t::init_conf();
    auto risk = R"(
    {
        "total_margin": 123456,
        "default_max_net_size": 15,
        "default_max_size": 100,
        "max_size": { "rb": 22 },
        "max_net_size": { "rb": 15 },
        "margin": { "rb": 0.14 },
        "long_yesterday": { "rb1705": 10 }
    }
    )";
    config_t::_load_conf("risk", risk);

    auto td = make_shared<recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto strat = make_shared<strategy_collector_t>();

    query_position_t position;
    auto* info = position.add_info();
    info->set_contract("rb1705");
    info->set_ydposition(10);
    msg_t pos = {msg_t::POS_STS, &position};
    ts->recv(pos);

    auto order = make_order("rb1705", 5, 100.0);
    msg_t msg = {msg_t::PLC_ORD, &order};
    ts->send(msg, strat);

    REQUIRE(strat->results().size() == 1);
    REQUIRE(strat->results().back().status() == order_result_t::ACCEPT);
}

TEST_CASE("trade_server init_query chains capital query after POS_STS", "[trade][trade_server]")
{
    config_t::init_conf();
    auto td = make_shared<recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);

    ts->init_query();

    REQUIRE(td->query_kinds().size() == 1);
    REQUIRE(td->query_kinds()[0] == query_order_t::POSITION);

    query_position_t position;
    position.set_succeed(true);
    position.add_info();
    msg_t pos = {msg_t::POS_STS, &position};
    ts->recv(pos);

    REQUIRE(td->query_kinds().size() == 2);
    REQUIRE(td->query_kinds()[1] == query_order_t::CUSTOMERCAPITAL);

    query_customercapital_t capital;
    capital.set_succeed(true);
    msg_t cap = {msg_t::CUSCAP_STS, &capital};
    ts->recv(cap);
}

TEST_CASE("trade_server failed POS_STS retry applies position", "[trade][trade_server]")
{
    config_t::init_conf();
    auto risk = R"(
    {
        "total_margin": 123456,
        "default_max_net_size": 100,
        "default_max_size": 100,
        "max_net_size": { "rb": 12 }
    }
    )";
    config_t::_load_conf("risk", risk);

    auto td = make_shared<recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto strat = make_shared<strategy_collector_t>();

    query_position_t failed;
    failed.set_succeed(false);
    msg_t failed_pos = {msg_t::POS_STS, &failed};
    ts->recv(failed_pos);

    query_position_t position;
    position.set_succeed(true);
    auto* info = position.add_info();
    info->set_contract("rb1705");
    info->set_ydposition(10);
    msg_t pos = {msg_t::POS_STS, &position};
    ts->recv(pos);

    auto order = make_order("rb1705", 3, 100.0);
    msg_t msg = {msg_t::PLC_ORD, &order};
    ts->send(msg, strat);

    REQUIRE(strat->results().size() == 1);
    REQUIRE(strat->results().back().done());
    REQUIRE(strat->results().back().status() == order_result_t::REJECT);
    REQUIRE(strat->results().back().reason() == order_result_t::EXCEED_MAX_POS);
}

TEST_CASE("trade_server reload_position resets POS_STS slot", "[trade][trade_server]")
{
    config_t::init_conf();
    auto risk = R"(
    {
        "total_margin": 123456,
        "default_max_net_size": 100,
        "default_max_size": 100,
        "max_net_size": { "rb": 12 }
    }
    )";
    config_t::_load_conf("risk", risk);

    auto td = make_shared<recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto strat = make_shared<strategy_collector_t>();

    query_position_t position;
    position.set_succeed(true);
    auto* info = position.add_info();
    info->set_contract("rb1705");
    info->set_ydposition(5);
    msg_t pos = {msg_t::POS_STS, &position};
    ts->recv(pos);

    query_position_t duplicate;
    duplicate.set_succeed(true);
    auto* dup_info = duplicate.add_info();
    dup_info->set_contract("rb1705");
    dup_info->set_ydposition(5);
    msg_t dup_pos = {msg_t::POS_STS, &duplicate};
    ts->recv(dup_pos);

    ts->reload_position();

    query_position_t second;
    second.set_succeed(true);
    auto* second_info = second.add_info();
    second_info->set_contract("rb1705");
    second_info->set_ydposition(5);
    msg_t second_pos = {msg_t::POS_STS, &second};
    ts->recv(second_pos);

    auto order = make_order("rb1705", 3, 100.0);
    msg_t msg = {msg_t::PLC_ORD, &order};
    ts->send(msg, strat);

    REQUIRE(strat->results().size() == 1);
    REQUIRE(strat->results().back().done());
    REQUIRE(strat->results().back().status() == order_result_t::REJECT);
    REQUIRE(strat->results().back().reason() == order_result_t::EXCEED_MAX_POS);
}

TEST_CASE("trade_server failed CUSCAP_STS retry applies capital", "[trade][trade_server]")
{
    config_t::init_conf();
    auto risk = R"(
    {
        "total_margin": 0,
        "default_max_net_size": 100,
        "default_max_size": 100,
        "margin": { "rb": 0.14 }
    }
    )";
    config_t::_load_conf("risk", risk);

    auto td = make_shared<recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto strat = make_shared<strategy_collector_t>();

    query_customercapital_t failed;
    failed.set_succeed(false);
    msg_t failed_cap = {msg_t::CUSCAP_STS, &failed};
    ts->recv(failed_cap);

    query_customercapital_t capital;
    capital.set_succeed(true);
    auto* cap_info = capital.add_info();
    cap_info->set_availablecapital(5000.0);
    msg_t cap = {msg_t::CUSCAP_STS, &capital};
    ts->recv(cap);

    auto order = make_order("rb1705", 10, 100.0);
    msg_t msg = {msg_t::PLC_ORD, &order};
    ts->send(msg, strat);

    REQUIRE(strat->results().size() == 1);
    REQUIRE(strat->results().back().status() == order_result_t::ACCEPT);
}

TEST_CASE("trade_server CUSCAP_STS does not override conf total_margin", "[trade][trade_server]")
{
    config_t::init_conf();
    auto risk = R"(
    {
        "total_margin": 100,
        "default_max_net_size": 100,
        "default_max_size": 100,
        "margin": { "rb": 0.14 }
    }
    )";
    config_t::_load_conf("risk", risk);

    auto td = make_shared<recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto strat = make_shared<strategy_collector_t>();

    query_customercapital_t capital;
    capital.set_succeed(true);
    auto* cap_info = capital.add_info();
    cap_info->set_availablecapital(5000.0);
    msg_t cap = {msg_t::CUSCAP_STS, &capital};
    ts->recv(cap);

    auto order = make_order("rb1705", 10, 100.0);
    msg_t msg = {msg_t::PLC_ORD, &order};
    ts->send(msg, strat);

    REQUIRE(strat->results().size() == 1);
    REQUIRE(strat->results().back().done());
    REQUIRE(strat->results().back().status() == order_result_t::REJECT);
    REQUIRE(strat->results().back().reason() == order_result_t::EXCEED_MARGIN);
}

TEST_CASE("trade_server CUSCAP_STS assigns capital when total_margin zero", "[trade][trade_server]")
{
    config_t::init_conf();
    auto risk = R"(
    {
        "total_margin": 0,
        "default_max_net_size": 100,
        "default_max_size": 100,
        "margin": { "rb": 0.14 }
    }
    )";
    config_t::_load_conf("risk", risk);

    auto td = make_shared<recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto strat = make_shared<strategy_collector_t>();

    query_customercapital_t capital;
    capital.set_succeed(true);
    auto* cap_info = capital.add_info();
    cap_info->set_availablecapital(5000.0);
    msg_t cap = {msg_t::CUSCAP_STS, &capital};
    ts->recv(cap);

    auto order = make_order("rb1705", 10, 100.0);
    msg_t msg = {msg_t::PLC_ORD, &order};
    ts->send(msg, strat);

    REQUIRE(strat->results().size() == 1);
    REQUIRE(strat->results().back().status() == order_result_t::ACCEPT);
}

TEST_CASE("trade_server reload_position second CUSCAP_STS skipped when conf capital", "[trade][trade_server]")
{
    config_t::init_conf();
    auto risk = R"(
    {
        "total_margin": 100,
        "default_max_net_size": 100,
        "default_max_size": 100,
        "margin": { "rb": 0.14 }
    }
    )";
    config_t::_load_conf("risk", risk);

    auto td = make_shared<recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto strat = make_shared<strategy_collector_t>();

    query_customercapital_t capital;
    capital.set_succeed(true);
    auto* cap_info = capital.add_info();
    cap_info->set_availablecapital(5000.0);
    msg_t cap = {msg_t::CUSCAP_STS, &capital};
    ts->recv(cap);

    ts->reload_position();

    query_customercapital_t second;
    second.set_succeed(true);
    auto* second_info = second.add_info();
    second_info->set_availablecapital(99999.0);
    msg_t second_cap = {msg_t::CUSCAP_STS, &second};
    ts->recv(second_cap);

    auto order = make_order("rb1705", 10, 100.0);
    msg_t msg = {msg_t::PLC_ORD, &order};
    ts->send(msg, strat);

    REQUIRE(strat->results().size() == 1);
    REQUIRE(strat->results().back().done());
    REQUIRE(strat->results().back().status() == order_result_t::REJECT);
    REQUIRE(strat->results().back().reason() == order_result_t::EXCEED_MARGIN);
}

TEST_CASE("trade_server reload_position second CUSCAP_STS assigns not accumulates", "[trade][trade_server]")
{
    config_t::init_conf();
    auto risk = R"(
    {
        "total_margin": 0,
        "default_max_net_size": 100,
        "default_max_size": 100,
        "margin": { "rb": 0.14 }
    }
    )";
    config_t::_load_conf("risk", risk);

    auto td = make_shared<recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto strat = make_shared<strategy_collector_t>();

    query_customercapital_t capital;
    capital.set_succeed(true);
    auto* cap_info = capital.add_info();
    cap_info->set_availablecapital(5000.0);
    msg_t cap = {msg_t::CUSCAP_STS, &capital};
    ts->recv(cap);

    ts->reload_position();

    query_customercapital_t second;
    second.set_succeed(true);
    auto* second_info = second.add_info();
    second_info->set_availablecapital(2000.0);
    msg_t second_cap = {msg_t::CUSCAP_STS, &second};
    ts->recv(second_cap);

    auto order = make_order("rb1705", 10, 100.0);
    msg_t msg = {msg_t::PLC_ORD, &order};
    ts->send(msg, strat);

    REQUIRE(strat->results().size() == 1);
    REQUIRE(strat->results().back().done());
    REQUIRE(strat->results().back().status() == order_result_t::REJECT);
    REQUIRE(strat->results().back().reason() == order_result_t::EXCEED_MARGIN);
}

TEST_CASE("trade_server routes every order result to the send receptor", "[trade][trade_server]")
{
    config_t::init_conf();
    auto td = make_shared<recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto send_receptor = make_shared<strategy_collector_t>();

    auto order = make_order("rb1705", 10, 100.0);
    msg_t msg = {msg_t::PLC_ORD, &order};
    ts->send(msg, send_receptor);

    REQUIRE(send_receptor->results().size() == 1);
    REQUIRE(send_receptor->results().back().status() == order_result_t::ACCEPT);
    const auto strategy_local_id = send_receptor->results().back().local_id();
    const uint64_t td_local_id = td->last_td_local_id();

    order_result_t fill;
    fill.set_contract("rb1705");
    fill.set_local_id(td_local_id);
    fill.set_status(order_result_t::FILLED);
    fill.set_done(true);
    fill.set_filled_volume(10);
    fill.set_remain_volume(0);
    fill.set_avg_filled_px(100.0);
    ts->recv(msg_t{msg_t::ORD_STS, &fill});

    REQUIRE(send_receptor->results().size() == 2);
    REQUIRE(send_receptor->results().back().local_id() == strategy_local_id);
    REQUIRE(send_receptor->results().back().status() == order_result_t::FILLED);
}

TEST_CASE("trade_server ignores NEW without pending strategy id", "[trade][trade_server]")
{
    config_t::init_conf();
    auto td = make_shared<recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto strat = make_shared<strategy_collector_t>();

    order_result_t orphan_new;
    orphan_new.set_local_id(4242);
    orphan_new.set_status(order_result_t::NEW);
    orphan_new.set_done(false);
    ts->recv(msg_t{msg_t::ORD_STS, &orphan_new});

    order_result_t orphan_fill;
    orphan_fill.set_contract("rb1705");
    orphan_fill.set_local_id(4242);
    orphan_fill.set_status(order_result_t::FILLED);
    orphan_fill.set_done(true);
    orphan_fill.set_filled_volume(1);
    orphan_fill.set_remain_volume(0);
    ts->recv(msg_t{msg_t::ORD_STS, &orphan_fill});

    REQUIRE(strat->results().empty());
}

TEST_CASE("trade_server self trade check is per contract", "[trade][trade_server][self_trade]")
{
    config_t::init_conf();
    auto td = make_shared<recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto strat = make_shared<strategy_collector_t>();

    auto sell = make_order("rb1705", -5, 3500.0);
    msg_t sell_msg = {msg_t::PLC_ORD, &sell};
    ts->send(sell_msg, strat);

    REQUIRE(strat->results().size() == 1);
    REQUIRE(strat->results().back().status() == order_result_t::ACCEPT);

    auto buy = make_order("rb1710", 5, 3600.0);
    msg_t buy_msg = {msg_t::PLC_ORD, &buy};
    ts->send(buy_msg, strat);

    REQUIRE(strat->results().size() == 2);
    REQUIRE(strat->results().back().status() == order_result_t::ACCEPT);
}

TEST_CASE("trade_server self trade check still rejects crossing same contract", "[trade][trade_server][self_trade]")
{
    config_t::init_conf();
    auto td = make_shared<recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto strat = make_shared<strategy_collector_t>();

    auto sell = make_order("rb1705", -5, 3500.0);
    msg_t sell_msg = {msg_t::PLC_ORD, &sell};
    ts->send(sell_msg, strat);

    REQUIRE(strat->results().size() == 1);
    REQUIRE(strat->results().back().status() == order_result_t::ACCEPT);

    auto buy = make_order("rb1705", 5, 3600.0);
    msg_t buy_msg = {msg_t::PLC_ORD, &buy};
    ts->send(buy_msg, strat);

    REQUIRE(strat->results().size() == 2);
    REQUIRE(strat->results().back().status() == order_result_t::REJECT);
    REQUIRE(strat->results().back().reason() == order_result_t::SELF_TRADE);
}

TEST_CASE("trade_server self trade view follows remain volume and done", "[trade][trade_server][self_trade]")
{
    config_t::init_conf();
    auto td = make_shared<recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto strat = make_shared<strategy_collector_t>();

    auto sell = make_order("rb1705", -10, 3500.0);
    msg_t sell_msg = {msg_t::PLC_ORD, &sell};
    ts->send(sell_msg, strat);

    REQUIRE(strat->results().size() == 1);
    REQUIRE(strat->results().back().status() == order_result_t::ACCEPT);
    const uint64_t td_id = td->last_td_local_id();

    order_result_t partial;
    partial.set_local_id(td_id);
    partial.set_contract("rb1705");
    partial.set_status(order_result_t::PARTIAL);
    partial.set_done(false);
    partial.set_direction(place_order_t::OPEN);
    partial.set_time_condition(place_order_t::IOC);
    partial.set_price(3500.0);
    partial.set_volume(-4);
    partial.set_filled_volume(-4);
    partial.set_cancel_volume(0);
    partial.set_remain_volume(-6);
    partial.set_target_px(3500.0);
    partial.set_target_vo(-10);
    partial.set_avg_filled_px(3500.0);
    ts->recv(msg_t{msg_t::ORD_STS, &partial});

    auto buy_after_partial = make_order("rb1705", 6, 3500.0);
    msg_t partial_msg = {msg_t::PLC_ORD, &buy_after_partial};
    ts->send(partial_msg, strat);

    REQUIRE(strat->results().size() == 3);
    REQUIRE(strat->results().back().status() == order_result_t::REJECT);
    REQUIRE(strat->results().back().reason() == order_result_t::SELF_TRADE);

    order_result_t done;
    done.set_local_id(td_id);
    done.set_contract("rb1705");
    done.set_status(order_result_t::FILLED);
    done.set_done(true);
    done.set_direction(place_order_t::OPEN);
    done.set_time_condition(place_order_t::IOC);
    done.set_price(3500.0);
    done.set_volume(-6);
    done.set_filled_volume(-10);
    done.set_cancel_volume(0);
    done.set_remain_volume(0);
    done.set_target_px(3500.0);
    done.set_target_vo(-10);
    done.set_avg_filled_px(3500.0);
    ts->recv(msg_t{msg_t::ORD_STS, &done});

    auto buy_after_done = make_order("rb1705", 10, 3500.0);
    msg_t done_msg = {msg_t::PLC_ORD, &buy_after_done};
    ts->send(done_msg, strat);

    REQUIRE(strat->results().size() == 5);
    REQUIRE(strat->results().back().status() == order_result_t::ACCEPT);
}

TEST_CASE("trade_server fill retains margin and close releases it", "[trade][trade_server][margin]")
{
    config_t::init_conf();
    auto risk = R"(
    {
        "total_margin": 2800,
        "default_max_net_size": 100,
        "default_max_size": 100,
        "close_order": { "rb": 10 },
        "margin": { "rb": 0.14 }
    }
    )";
    config_t::_load_conf("risk", risk);

    auto td = make_shared<recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto strat = make_shared<strategy_collector_t>();

    auto open_order = make_order("rb1705", 10, 100.0);
    msg_t open_msg = {msg_t::PLC_ORD, &open_order};
    ts->send(open_msg, strat);
    REQUIRE(strat->results().back().status() == order_result_t::ACCEPT);

    auto open_fill = make_fill(td->last_td_local_id(), "rb1705", 10, 100.0, place_order_t::OPEN);
    ts->recv(msg_t{msg_t::ORD_STS, &open_fill});

    auto rejected_add = make_order("rb1705", 1, 100.0);
    msg_t rejected_add_msg = {msg_t::PLC_ORD, &rejected_add};
    ts->send(rejected_add_msg, strat);
    REQUIRE(strat->results().back().status() == order_result_t::REJECT);
    REQUIRE(strat->results().back().reason() == order_result_t::EXCEED_MARGIN);

    auto close_order = make_order("rb1705", -5, 100.0);
    close_order.set_direction(place_order_t::CLOSE_TODAY);
    msg_t close_msg = {msg_t::PLC_ORD, &close_order};
    ts->send(close_msg, strat);
    REQUIRE(strat->results().back().status() == order_result_t::ACCEPT);

    auto close_fill = make_fill(td->last_td_local_id(), "rb1705", -5, 100.0, place_order_t::CLOSE_TODAY);
    ts->recv(msg_t{msg_t::ORD_STS, &close_fill});

    auto still_rejected = make_order("rb1705", 6, 100.0);
    msg_t still_rejected_msg = {msg_t::PLC_ORD, &still_rejected};
    ts->send(still_rejected_msg, strat);
    REQUIRE(strat->results().back().status() == order_result_t::REJECT);
    REQUIRE(strat->results().back().reason() == order_result_t::EXCEED_MARGIN);

    auto accepted_add = make_order("rb1705", 5, 100.0);
    msg_t accepted_add_msg = {msg_t::PLC_ORD, &accepted_add};
    ts->send(accepted_add_msg, strat);
    REQUIRE(strat->results().back().status() == order_result_t::ACCEPT);
}

TEST_CASE("trade_server cancel releases inflight margin", "[trade][trade_server][margin]")
{
    config_t::init_conf();
    auto risk = R"(
    {
        "total_margin": 2800,
        "default_max_net_size": 100,
        "default_max_size": 100,
        "margin": { "rb": 0.14 }
    }
    )";
    config_t::_load_conf("risk", risk);

    auto td = make_shared<recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto strat = make_shared<strategy_collector_t>();

    auto first = make_order("rb1705", 10, 100.0);
    msg_t first_msg = {msg_t::PLC_ORD, &first};
    ts->send(first_msg, strat);
    REQUIRE(strat->results().back().status() == order_result_t::ACCEPT);

    order_result_t cancelled;
    cancelled.set_contract("rb1705");
    cancelled.set_local_id(td->last_td_local_id());
    cancelled.set_status(order_result_t::CANCEL);
    cancelled.set_done(true);
    cancelled.set_direction(place_order_t::OPEN);
    cancelled.set_time_condition(place_order_t::IOC);
    cancelled.set_price(100.0);
    cancelled.set_volume(0);
    cancelled.set_cancel(10);
    cancelled.set_filled_volume(0);
    cancelled.set_cancel_volume(10);
    cancelled.set_remain_volume(0);
    cancelled.set_target_px(100.0);
    cancelled.set_target_vo(10);
    ts->recv(msg_t{msg_t::ORD_STS, &cancelled});

    auto second = make_order("rb1705", 10, 100.0);
    msg_t second_msg = {msg_t::PLC_ORD, &second};
    ts->send(second_msg, strat);
    REQUIRE(strat->results().back().status() == order_result_t::ACCEPT);
}

TEST_CASE("trade_server converts broker available capital to total margin budget", "[trade][trade_server][margin]")
{
    config_t::init_conf();
    auto risk = R"(
    {
        "total_margin": 0,
        "default_max_net_size": 100,
        "default_max_size": 100,
        "close_order": { "rb": 10 },
        "margin": { "rb": 0.14 }
    }
    )";
    config_t::_load_conf("risk", risk);

    auto td = make_shared<recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto strat = make_shared<strategy_collector_t>();
    ts->reset_margin(2800);

    auto open_order = make_order("rb1705", 10, 100.0);
    msg_t open_msg = {msg_t::PLC_ORD, &open_order};
    ts->send(open_msg, strat);
    REQUIRE(strat->results().back().status() == order_result_t::ACCEPT);

    auto open_fill = make_fill(td->last_td_local_id(), "rb1705", 10, 100.0, place_order_t::OPEN);
    ts->recv(msg_t{msg_t::ORD_STS, &open_fill});

    query_customercapital_t capital;
    capital.set_succeed(true);
    capital.add_info()->set_availablecapital(100.0);
    ts->recv(msg_t{msg_t::CUSCAP_STS, &capital});

    auto close_order = make_order("rb1705", -5, 100.0);
    close_order.set_direction(place_order_t::CLOSE_TODAY);
    msg_t close_msg = {msg_t::PLC_ORD, &close_order};
    ts->send(close_msg, strat);
    REQUIRE(strat->results().back().status() == order_result_t::ACCEPT);

    auto close_fill = make_fill(td->last_td_local_id(), "rb1705", -5, 100.0, place_order_t::CLOSE_TODAY);
    ts->recv(msg_t{msg_t::ORD_STS, &close_fill});

    auto reopen = make_order("rb1705", 5, 100.0);
    msg_t reopen_msg = {msg_t::PLC_ORD, &reopen};
    ts->send(reopen_msg, strat);
    REQUIRE(strat->results().back().status() == order_result_t::ACCEPT);
}

TEST_CASE("order handler tracks position from order responses without querying Ts", "[trade][position]")
{
    config_t::init_conf();
    auto td = make_shared<recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto pm = make_shared<ploutus::pricer::strategy::position_monitor_t>(
        "rb1705", "fixed", 0.0, 1.0, 19.0);
    auto handler = make_shared<ploutus::pricer::strategy::order_handler_t>(
        "rb1705", "local_position", 1.0, pm, ts, nullptr);

    handler->gfd_limit_order(12345, 5, 100.0);
    REQUIRE(handler->get_position().theo_position == 5);
    REQUIRE(handler->get_position().current_position == 0);

    auto fill = make_fill(td->last_td_local_id(), "rb1705", 5, 100.0, place_order_t::OPEN);
    ts->recv(msg_t{ msg_t::ORD_STS, &fill });
    REQUIRE(handler->get_position().current_position == 5);
    REQUIRE(handler->get_position().theo_position == 0);

    ts->recv(msg_t{ msg_t::ORD_STS, &fill });
    REQUIRE(handler->get_position().current_position == 5);
}

TEST_CASE("order ledger reconciles strategy owned positions and ignores duplicate fills", "[trade][reconciliation]")
{
    config_t::init_conf();
    order_ledger_t ledger(true);
    auto first = make_shared<strategy_collector_t>();
    auto second = make_shared<strategy_collector_t>();
    const uint64_t first_owner = ledger.owner_id(first);
    const uint64_t second_owner = ledger.owner_id(second);

    const auto place = [&](const uint64_t id, const uint64_t owner, const int64_t volume)
    {
        auto order = make_order("rb1705", volume, 100.0);
        order_result_t initial;
        initial.set_contract("rb1705");
        initial.set_status(order_result_t::NEW);
        initial.set_done(false);
        initial.set_direction(place_order_t::OPEN);
        initial.set_price(100.0);
        initial.set_remain_volume(volume);
        initial.set_filled_volume(0);
        initial.set_cancel_volume(0);
        initial.set_target_px(100.0);
        initial.set_target_vo(volume);
        decision_t decision(place_order_t::OPEN);
        ledger.place(id, decision, order, initial, owner);
    };

    place(1, first_owner, 5);
    const auto first_fill = make_fill(1, "rb1705", 5, 100.0, place_order_t::OPEN);
    REQUIRE(ledger.apply(1, first_fill));
    REQUIRE(ledger.strategy_position(first_owner, "rb1705").volume == 5);
    REQUIRE(ledger.strategy_position(second_owner, "rb1705").volume == 0);

    place(2, second_owner, 3);
    const auto second_fill = make_fill(2, "rb1705", 3, 100.0, place_order_t::OPEN);
    REQUIRE(ledger.apply(2, second_fill));
    REQUIRE(ledger.view("rb1705").pos.bought == 8);
    REQUIRE(ledger.strategy_position(first_owner, "rb1705").volume == 5);
    REQUIRE(ledger.strategy_position(second_owner, "rb1705").volume == 3);

    REQUIRE(ledger.apply(1, first_fill));
    REQUIRE(ledger.view("rb1705").pos.bought == 8);
    REQUIRE(ledger.strategy_position(first_owner, "rb1705").volume == 5);

    auto inconsistent = first_fill;
    inconsistent.set_filled_volume(6);
    REQUIRE_FALSE(ledger.apply(1, inconsistent));
    REQUIRE(ledger.view("rb1705").pos.bought == 8);
}

TEST_CASE("order ledger closes and reverses strategy owned positions correctly", "[trade][reconciliation]")
{
    config_t::init_conf();
    order_ledger_t ledger(true);
    auto first = make_shared<strategy_collector_t>();
    auto second = make_shared<strategy_collector_t>();
    auto third = make_shared<strategy_collector_t>();
    const uint64_t first_owner = ledger.owner_id(first);
    const uint64_t second_owner = ledger.owner_id(second);
    const uint64_t third_owner = ledger.owner_id(third);

    const auto place = [&](const uint64_t id, const uint64_t owner, const int64_t volume)
    {
        auto order = make_order("rb1705", volume, 100.0);
        order_result_t initial;
        initial.set_contract("rb1705");
        initial.set_status(order_result_t::NEW);
        initial.set_done(false);
        initial.set_direction(place_order_t::OPEN);
        initial.set_price(100.0);
        initial.set_remain_volume(volume);
        initial.set_filled_volume(0);
        initial.set_cancel_volume(0);
        initial.set_target_px(100.0);
        initial.set_target_vo(volume);

        decision_t decision(place_order_t::OPEN);
        ledger.place(id, decision, order, initial, owner);
    };

    place(1, first_owner, 5);
    REQUIRE(ledger.apply(1, make_fill(1, "rb1705", 5, 100.0, place_order_t::OPEN)));
    place(2, first_owner, -2);
    REQUIRE(ledger.apply(2, make_fill(2, "rb1705", -2, 101.0, place_order_t::OPEN)));

    auto first_position = ledger.strategy_position(first_owner, "rb1705");
    REQUIRE(first_position.volume == 3);
    REQUIRE(first_position.avg_filled_price == 100.0);

    place(3, second_owner, 5);
    REQUIRE(ledger.apply(3, make_fill(3, "rb1705", 5, 100.0, place_order_t::OPEN)));
    place(4, second_owner, -5);
    REQUIRE(ledger.apply(4, make_fill(4, "rb1705", -5, 102.0, place_order_t::OPEN)));

    const auto second_position = ledger.strategy_position(second_owner, "rb1705");
    REQUIRE(second_position.volume == 0);
    REQUIRE(std::isnan(second_position.avg_filled_price));

    place(5, third_owner, 5);
    REQUIRE(ledger.apply(5, make_fill(5, "rb1705", 5, 100.0, place_order_t::OPEN)));
    place(6, third_owner, -8);
    REQUIRE(ledger.apply(6, make_fill(6, "rb1705", -8, 103.0, place_order_t::OPEN)));

    const auto third_position = ledger.strategy_position(third_owner, "rb1705");
    REQUIRE(third_position.volume == -3);
    REQUIRE(third_position.avg_filled_price == 103.0);
}

TEST_CASE("order ledger adds occupied margin to broker available capital", "[trade][margin]")
{
    config_t::init_conf();
    auto risk = R"(
    {
        "total_margin": 0,
        "default_max_net_size": 100,
        "default_max_size": 100,
        "margin": { "rb": 0.14 }
    }
    )";
    config_t::_load_conf("risk", risk);

    order_ledger_t ledger(true);
    auto order = make_order("rb1705", 10, 100.0);
    order_result_t initial;
    initial.set_contract("rb1705");
    initial.set_status(order_result_t::NEW);
    initial.set_done(false);
    initial.set_direction(place_order_t::OPEN);
    initial.set_price(100.0);
    initial.set_volume(0);
    initial.set_filled_volume(0);
    initial.set_cancel_volume(0);
    initial.set_remain_volume(10);
    initial.set_target_px(100.0);
    initial.set_target_vo(10);

    decision_t decision(place_order_t::OPEN);
    ledger.place(1, decision, order, initial);
    const auto fill = make_fill(1, "rb1705", 10, 100.0, place_order_t::OPEN);
    ledger.apply(1, fill);
    REQUIRE(ledger.view("rb1705").total_margin_cost == Approx(2660.0));

    query_customercapital_t capital;
    capital.set_succeed(true);
    capital.add_info()->set_availablecapital(100.0);
    ledger.on_capital(capital);
    REQUIRE(ledger.view("rb1705").margin_budget == Approx(2760.0));
}
