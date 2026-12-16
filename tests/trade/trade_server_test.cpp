/*
 * Unit tests for ploutus::trade::trade_server_t.
 */

#include "td_fake.h"
#include "config_fake.h"

#include <protobuf/order_t.pb.h>
#include <protobuf/query_t.pb.h>
#include <ploutus/trade/server/trade_server_t.h>
#include <ploutus/interface/order_recovery_i.h>
#include <ploutus/interface/external_order_source_i.h>
#include <ploutus/trade/self_trade/self_trader_t.h>
#include <ploutus/backtest/exchange/td_rander_t.h>
#include <ploutus/pricer/strategy/order_handler_t.h>
#include <ploutus/log/logger_t.h>
#include <ploutus/monitor/alert_center_t.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <fstream>
#include <functional>
#include <future>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <sstream>
#include <thread>
#include <vector>
#include <catch.hpp>

using namespace std;
using namespace ploutus;
using namespace ploutus::i;
using namespace ploutus::trade;
using namespace ploutus::protobuf;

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
                    if (on_result) on_result(results_.back());
                }
            }

            const vector<order_result_t>& results() const { return results_; }

            void clear() { results_.clear(); }

            std::function<void(const order_result_t&)> on_result;

        private:
            vector<order_result_t> results_;
    };

    class report_recording_td_t : public sender_i
    {
        public:
            void report(order_result_t& result)
            {
                recipients.at(result.local_id())->recv(msg_t{msg_t::ORD_STS, &result});
            }

        protected:
            std::map<uint64_t, shared_ptr<receptor_i>> recipients;
    };

    class recording_td_t final : public report_recording_td_t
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
            // Ts 工作线程里发查询、测试线程里读，用原子计数
            int capital_queries() const { return capital_queries_.load(); }
            int position_queries() const { return position_queries_.load(); }

            // 每笔报单进柜台前调用（在 Ts 工作线程上）；测试用它把工作线程卡在某一步。发单前设置
            function<void()> before_place;

            void send(msg_t& req, shared_ptr<receptor_i> receptor) override
            {
                if (req.type == msg_t::PLC_ORD)
                {
                    if (before_place) before_place();

                    auto& place = *static_cast<place_order_t*>(req.buf);
                    last_td_local_id_ = ++next_td_id_;
                    recipients[last_td_local_id_] = receptor;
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
                    if (query_kinds_.back() == query_order_t::CUSTOMERCAPITAL) ++capital_queries_;

                    if (query_kinds_.back() == query_order_t::POSITION) ++position_queries_;
                    return;
                }
            }

        private:
            uint64_t next_td_id_ = 1000;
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
            std::atomic<int> capital_queries_{0};
            std::atomic<int> position_queries_{0};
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

    class batch_recording_td_t final : public report_recording_td_t
    {
        public:
            const vector<uint64_t>& td_local_ids() const { return td_local_ids_; }

            void enable_nested_submission(
                const shared_ptr<trade_server_t>& ts,
                const shared_ptr<strategy_collector_t>& strat)
            {
                nested_plc_ = true;
                ts_ = ts;
                strat_ = strat;
            }

            void send(msg_t& req, shared_ptr<receptor_i> receptor) override
            {
                REQUIRE(req.type == msg_t::PLC_ORD);
                const auto& order = *static_cast<const place_order_t*>(req.buf);
                const auto td_id = ++next_td_id_;
                td_local_ids_.push_back(td_id);
                recipients[td_id] = receptor;
                emit_new_accept(td_id, order, receptor);

                auto ts = ts_.lock();
                if (nested_plc_ && td_local_ids_.size() == 1 && ts && strat_)
                {
                    auto nested = make_order("rb1705", 3, 101.0);
                    msg_t request = { msg_t::PLC_ORD, &nested };
                    ts->send(request, strat_);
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
            weak_ptr<trade_server_t> ts_;
            shared_ptr<strategy_collector_t> strat_;
    };

    class controlled_td_t final : public sender_i
    {
        public:
            struct submission_t
            {
                place_order_t order;
                weak_ptr<receptor_i> receptor;
            };

            void send(msg_t& request, shared_ptr<receptor_i> receptor) override
            {
                if (request.type == msg_t::PLC_ORD)
                {
                    submissions.push_back({*static_cast<const place_order_t*>(request.buf), receptor});
                }
                else if (request.type == msg_t::ABT_ORD)
                {
                    cancels.push_back(*static_cast<const cancel_order_t*>(request.buf));
                }
            }

            void accept(size_t index, uint64_t td_id)
            {
                const auto& submitted = submissions.at(index);
                const auto receptor = submitted.receptor.lock();
                REQUIRE(receptor != nullptr);
                const auto& order = submitted.order;
                auto report = make_fill(td_id, order.contract(), order.volume(), order.price(), order.direction());
                report.set_status(order_result_t::ACCEPT);
                report.set_done(false);
                report.set_filled_volume(0);
                report.set_remain_volume(order.volume());
                report.set_exchange_id("exchange-b");
                receptor->recv(msg_t{ msg_t::ORD_STS, &report });
            }

            vector<submission_t> submissions;
            vector<cancel_order_t> cancels;
    };

    class uncertain_td_t final : public sender_i, public order_recovery_i
    {
        public:
            void send(msg_t& request, shared_ptr<receptor_i> receptor) override
            {
                if (request.type == msg_t::PLC_ORD)
                {
                    ++placements;
                    const auto& order = *static_cast<const place_order_t*>(request.buf);
                    report = make_fill(17, order.contract(), order.volume(), order.price(), order.direction());
                    report.set_status(order_result_t::NEW);
                    report.set_done(false);
                    report.set_filled_volume(0);
                    report.set_remain_volume(order.volume());
                    report.set_broker_session("session-a");
                    recipient = receptor;
                    receptor->recv(msg_t{msg_t::ORD_STS, &report});
                }
                else
                {
                    ++cancels;
                }
                throw std::runtime_error("broker response lost");
            }

            void reconcile_order(uint64_t td_id, const string& session, const string& contract,
                                 const shared_ptr<receptor_i>& receptor) override
            {
                if (td_id == 17 && session == "session-a" && contract == report.contract() && receptor == recipient)
                {
                    std::call_once(first_query, [this] { queried.set_value(); });
                }
            }

            std::once_flag first_query;
            std::promise<void> queried;
            shared_ptr<receptor_i> recipient;
            order_result_t report;
            unsigned placements = 0;
            unsigned cancels = 0;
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
    ts->wait_idle();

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
    td->report(fill);
    ts->wait_idle();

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
    ts->wait_idle();

    REQUIRE(strat->results().size() == 1);
    const auto strategy_local_id = strat->results().back().local_id();
    const auto td_local_id = td->last_td_local_id();
    REQUIRE(strategy_local_id != td_local_id);

    cancel_order_t cancel;
    cancel.set_local_id(strategy_local_id);
    msg_t abt = {msg_t::ABT_ORD, &cancel};
    ts->send(abt, strat);
    ts->wait_idle();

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
    order.set_logical_id(41);
    msg_t msg = {msg_t::PLC_ORD, &order};
    ts->send(msg, strat);
    ts->wait_idle();

    // 策略按 logical_id 认领第一条回报：本地拒单也要带回
    REQUIRE(strat->results().size() == 1);
    REQUIRE(strat->results().back().done());
    REQUIRE(strat->results().back().status() == order_result_t::REJECT);
    REQUIRE(strat->results().back().reason() == order_result_t::EXCEED_MAX_POS);
    REQUIRE(strat->results().back().logical_id() == 41);
    REQUIRE_FALSE(td->cancel_seen());
    REQUIRE(td->last_td_local_id() == 0);

    const auto rejected_local_id = strat->results().back().local_id();
    REQUIRE_FALSE(ts->has_receptor_for_test(rejected_local_id));

    auto ok_order = make_order("rb1705", 10, 3200.0);
    ok_order.set_logical_id(42);
    msg_t ok_msg = {msg_t::PLC_ORD, &ok_order};
    ts->send(ok_msg, strat);
    ts->wait_idle();

    REQUIRE(strat->results().size() == 2);
    REQUIRE(strat->results().back().status() == order_result_t::ACCEPT);
    REQUIRE(strat->results().back().logical_id() == 42);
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
    td->report(fill);
    ts->wait_idle();

    // 柜台回报不带 logical_id，Ts 按下单请求补上
    REQUIRE(strat->results().size() == 3);
    REQUIRE(strat->results().back().local_id() == success_local_id);
    REQUIRE(strat->results().back().status() == order_result_t::FILLED);
    REQUIRE(strat->results().back().logical_id() == 42);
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
    ts->wait_idle();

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
    td->report(fill);
    ts->wait_idle();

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
    ts->wait_idle();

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
    ts->wait_idle();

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
    ts->wait_idle();

    REQUIRE(strat->results().size() == 1);
    const auto strategy_local_id = strat->results().back().local_id();
    const auto td_local_id = td->last_td_local_id();
    REQUIRE(strategy_local_id != td_local_id);

    cancel_order_t cancel;
    cancel.set_local_id(strategy_local_id);
    cancel.set_exchange_id("EX789");
    msg_t ext_abt = {msg_t::EXT_ABT, &cancel};
    ts->send(ext_abt, strat);
    ts->wait_idle();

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
    ts->wait_idle();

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
    ts->wait_idle();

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
    ts->wait_idle();
    ts->recv(pos);
    ts->wait_idle();

    query_customercapital_t capital;
    msg_t cap = {msg_t::CUSCAP_STS, &capital};
    ts->recv(cap);
    ts->wait_idle();
    ts->recv(cap);
    ts->wait_idle();
}

TEST_CASE("trade_server batch place preserves each order id", "[trade][trade_server]")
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
    ts->wait_idle();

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
    td->report(first_fill);
    ts->wait_idle();

    order_result_t second_fill;
    second_fill.set_contract("rb1705");
    second_fill.set_local_id(td->td_local_ids()[1]);
    second_fill.set_status(order_result_t::FILLED);
    second_fill.set_done(true);
    second_fill.set_filled_volume(6);
    second_fill.set_remain_volume(0);
    second_fill.set_avg_filled_px(101.0);
    td->report(second_fill);
    ts->wait_idle();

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
    td->enable_nested_submission(ts, strat);

    auto batch = make_batch({
        make_order("rb1705", 5, 100.0),
        make_order("rb1705", 6, 101.0),
    });
    msg_t msg = {msg_t::BAT_PLC_ORD, &batch};
    ts->send(msg, strat);
    ts->wait_idle();

    REQUIRE(strat->results().size() == 3);
    REQUIRE(strat->results()[0].status() == order_result_t::ACCEPT);
    REQUIRE(strat->results()[1].status() == order_result_t::ACCEPT);
    REQUIRE(strat->results()[2].status() == order_result_t::ACCEPT);
    const auto nested_strategy_id = strat->results()[2].local_id();
    REQUIRE(td->td_local_ids().size() == 3);
    const auto nested_td_id = td->td_local_ids().back();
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
    td->report(nested_fill);
    ts->wait_idle();

    REQUIRE(strat->results().back().local_id() == nested_strategy_id);
    REQUIRE(strat->results().back().status() == order_result_t::FILLED);
}

TEST_CASE("trade server correlates out-of-order reports and defers cancellation per order", "[trade][trade_server]")
{
    config_t::init_conf();
    auto td = make_shared<controlled_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto first = make_shared<strategy_collector_t>();
    auto second = make_shared<strategy_collector_t>();
    auto third = make_shared<strategy_collector_t>();
    const auto first_id = ts->submit_order(make_order("rb1705", 2, 99.0), first);
    const auto second_id = ts->submit_order(make_order("rb1705", 3, 100.0), second);
    ts->wait_idle();
    REQUIRE(first_id != 0);
    REQUIRE(first_id < second_id);
    REQUIRE(td->submissions.size() == 2);

    cancel_order_t cancel;
    cancel.set_local_id(second_id);
    msg_t request = { msg_t::ABT_ORD, &cancel };
    ts->send(request, second);
    ts->send(request, second);
    ts->wait_idle();
    REQUIRE(td->cancels.empty());

    // B 的 ACCEPT 先到，A 没有回报。重复的 NEW 不会消耗另一个关联。
    td->accept(1, 202);
    const auto second_td_receptor = td->submissions[1].receptor.lock();
    REQUIRE(second_td_receptor != nullptr);
    order_result_t duplicate_new;
    duplicate_new.set_local_id(202);
    duplicate_new.set_status(order_result_t::NEW);
    duplicate_new.set_done(false);
    second_td_receptor->recv(msg_t{ msg_t::ORD_STS, &duplicate_new });
    second_td_receptor->recv(msg_t{ msg_t::ORD_STS, &duplicate_new });
    ts->wait_idle();
    REQUIRE(first->results().empty());
    REQUIRE(second->results().size() == 1);
    REQUIRE(second->results().back().local_id() == second_id);
    REQUIRE(td->cancels.size() == 1);
    REQUIRE(td->cancels.back().local_id() == 202);
    REQUIRE(td->cancels.back().exchange_id() == "exchange-b");
    REQUIRE(ts->strategy_inflight_volume("rb1705", first) == 2);

    const auto third_id = ts->submit_order(make_order("rb1705", 1, 101.0), third);
    ts->wait_idle();
    REQUIRE(third_id > second_id);
    td->accept(2, 202);
    ts->wait_idle();
    REQUIRE(third->results().empty());

    td->accept(2, 303);
    auto fill = make_fill(202, "rb1705", 3, 100.0, place_order_t::OPEN);
    second_td_receptor->recv(msg_t{ msg_t::ORD_STS, &fill });
    second_td_receptor->recv(msg_t{ msg_t::ORD_STS, &duplicate_new });
    ts->wait_idle();
    REQUIRE(first->results().empty());
    REQUIRE(second->results().size() == 2);
    REQUIRE(second->results().back().local_id() == second_id);
    REQUIRE(second->results().back().done());
    REQUIRE(third->results().size() == 1);
    REQUIRE(third->results().back().local_id() == third_id);
    REQUIRE(ts->strategy_position("rb1705", second).volume == 3);

    // A 没拿到柜台单号，仍可通过原接收者收到明确拒单并释放占用。
    const auto first_td_receptor = td->submissions[0].receptor.lock();
    REQUIRE(first_td_receptor != nullptr);
    auto reject = make_fill(0, "rb1705", 2, 99.0, place_order_t::OPEN);
    reject.clear_local_id();
    reject.set_status(order_result_t::REJECT);
    reject.set_filled_volume(0);
    reject.set_cancel_volume(2);
    first_td_receptor->recv(msg_t{ msg_t::ORD_STS, &reject });
    ts->wait_idle();
    REQUIRE(first->results().size() == 1);
    REQUIRE(first->results().back().local_id() == first_id);
    REQUIRE(first->results().back().status() == order_result_t::REJECT);
    REQUIRE(ts->strategy_inflight_volume("rb1705", first) == 0);
}

TEST_CASE("trade server waits for cancel identifiers and checks the order owner", "[trade][trade_server]")
{
    config_t::init_conf();
    auto td = make_shared<controlled_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto owner = make_shared<strategy_collector_t>();
    auto stranger = make_shared<strategy_collector_t>();
    const auto id = ts->submit_order(make_order("rb1705", 3, 100.0), owner);
    ts->wait_idle();
    auto recipient = td->submissions.front().receptor.lock();
    REQUIRE(recipient != nullptr);

    cancel_order_t cancel;
    cancel.set_local_id(id);
    msg_t request{msg_t::ABT_ORD, &cancel};
    ts->send(request, stranger);
    auto report = make_fill(55, "rb1705", 1, 100.0, place_order_t::OPEN);
    report.set_target_vo(3);
    report.set_status(order_result_t::PARTIAL);
    report.set_remain_volume(2);
    report.set_done(false);
    report.set_cancel_ready(false);
    recipient->recv(msg_t{msg_t::ORD_STS, &report});
    ts->wait_idle();
    REQUIRE(stranger->results().size() == 1);
    REQUIRE(stranger->results().front().status() == order_result_t::REJECT);
    REQUIRE(ts->strategy_position("rb1705", owner).volume == 1);
    REQUIRE(td->cancels.empty());

    ts->send(request, owner);
    ts->send(request, owner);
    auto stale = make_fill(55, "rb1705", 3, 100.0, place_order_t::OPEN);
    ts->recv(msg_t{msg_t::ORD_STS, &stale});
    ts->wait_idle();
    REQUIRE(td->cancels.empty());
    REQUIRE(ts->strategy_inflight_volume("rb1705", owner) == 2);

    report.set_cancel_ready(true);
    report.set_exchange_id("sys-55");
    recipient->recv(msg_t{msg_t::ORD_STS, &report});
    ts->send(request, owner);
    ts->wait_idle();
    REQUIRE(td->cancels.size() == 1);
    REQUIRE(td->cancels.front().exchange_id() == "sys-55");
}

TEST_CASE("uncertain requests are reconciled without resubmitting the order", "[trade][trade_server]")
{
    config_t::init_conf();
    auto td = make_shared<uncertain_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto owner = make_shared<strategy_collector_t>();
    auto queried = td->queried.get_future();
    const auto id = ts->submit_order(make_order("rb1705", 3, 100.0), owner);
    ts->wait_idle();
    REQUIRE(ts->pending_requests().at(id) == trade_server_t::pending_request_t::place);
    REQUIRE(ts->strategy_inflight_volume("rb1705", owner) == 3);
    REQUIRE(queried.wait_for(std::chrono::seconds(10)) == std::future_status::ready);
    auto report = td->report;
    report.set_status(order_result_t::ACCEPT);
    td->recipient->recv(msg_t{msg_t::ORD_STS, &report});
    ts->wait_idle();
    REQUIRE(ts->pending_requests().empty());
    REQUIRE(td->placements == 1);

    cancel_order_t cancel;
    cancel.set_local_id(id);
    msg_t request{msg_t::ABT_ORD, &cancel};
    ts->send(request, owner);
    ts->send(request, owner);
    td->recipient->recv(msg_t{msg_t::ORD_STS, &report});
    ts->wait_idle();
    REQUIRE(td->cancels == 1);
    REQUIRE(ts->pending_requests().at(id) == trade_server_t::pending_request_t::cancel);
    report.set_status(order_result_t::CANCEL_REJECTED);
    td->recipient->recv(msg_t{msg_t::ORD_STS, &report});
    ts->wait_idle();
    REQUIRE(ts->pending_requests().empty());
    REQUIRE(ts->strategy_inflight_volume("rb1705", owner) == 3);
    ts->send(request, owner);
    auto fill = make_fill(17, "rb1705", 3, 100.0, place_order_t::OPEN);
    td->recipient->recv(msg_t{msg_t::ORD_STS, &fill});
    ts->wait_idle();
    REQUIRE(td->cancels == 2);
    REQUIRE(ts->pending_requests().empty());
    REQUIRE(ts->strategy_position("rb1705", owner).volume == 3);
}

TEST_CASE("last trade server handle can be released in the strategy callback", "[trade][trade_server]")
{
    config_t::init_conf();
    auto td = make_shared<controlled_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto owner = make_shared<strategy_collector_t>();
    ts->submit_order(make_order("rb1705", 1, 100.0), owner);
    ts->wait_idle();
    auto released = make_shared<std::promise<void>>();
    auto done = released->get_future();
    std::promise<void> report_delivered;
    const auto delivered = report_delivered.get_future().share();
    owner->on_result = [server = std::move(ts), released, delivered](const order_result_t&) mutable
    {
        delivered.wait();
        server.reset();
        released->set_value();
    };
    td->accept(0, 99);
    report_delivered.set_value();
    REQUIRE(done.wait_for(std::chrono::seconds(5)) == std::future_status::ready);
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
    info->set_usemargin(2660.0);
    msg_t pos = {msg_t::POS_STS, &position};
    ts->recv(pos);
    ts->wait_idle();

    auto order = make_order("rb1705", 5, 100.0);
    msg_t msg = {msg_t::PLC_ORD, &order};
    ts->send(msg, strat);
    ts->wait_idle();

    REQUIRE(strat->results().size() == 1);
    REQUIRE(strat->results().back().status() == order_result_t::ACCEPT);
}

TEST_CASE("trade_server init_query chains capital query after POS_STS", "[trade][trade_server]")
{
    config_t::init_conf();
    auto td = make_shared<recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);

    ts->init_query();
    ts->wait_idle();

    REQUIRE(td->query_kinds().size() == 1);
    REQUIRE(td->query_kinds()[0] == query_order_t::POSITION);

    auto strat = make_shared<strategy_collector_t>();
    auto order = make_order("rb1705", 1, 100.0);
    msg_t request = { msg_t::PLC_ORD, &order };
    ts->send(request, strat);
    ts->wait_idle();
    REQUIRE(strat->results().back().status() == order_result_t::REJECT);
    REQUIRE(strat->results().back().reason() == order_result_t::POSITION_NOT_READY);

    query_position_t position;
    position.set_succeed(true);
    position.add_info();
    msg_t pos = {msg_t::POS_STS, &position};
    ts->recv(pos);
    ts->wait_idle();

    REQUIRE(td->query_kinds().size() == 2);
    REQUIRE(td->query_kinds()[1] == query_order_t::CUSTOMERCAPITAL);

    query_customercapital_t capital;
    capital.set_succeed(true);
    msg_t cap = {msg_t::CUSCAP_STS, &capital};
    ts->recv(cap);
    ts->wait_idle();

    ts->send(request, strat);
    ts->wait_idle();
    REQUIRE(strat->results().back().status() == order_result_t::ACCEPT);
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
    ts->wait_idle();

    query_position_t position;
    position.set_succeed(true);
    auto* info = position.add_info();
    info->set_contract("rb1705");
    info->set_ydposition(10);
    msg_t pos = {msg_t::POS_STS, &position};
    ts->recv(pos);
    ts->wait_idle();

    auto order = make_order("rb1705", 3, 100.0);
    msg_t msg = {msg_t::PLC_ORD, &order};
    ts->send(msg, strat);
    ts->wait_idle();

    REQUIRE(strat->results().size() == 1);
    REQUIRE(strat->results().back().done());
    REQUIRE(strat->results().back().status() == order_result_t::REJECT);
    REQUIRE(strat->results().back().reason() == order_result_t::EXCEED_MAX_POS);
}

TEST_CASE("trade_server reload_position accepts a fresh snapshot without accumulating it", "[trade][trade_server]")
{
    config_t::init_conf();
    auto risk = R"(
    {
        "total_margin": 123456,
        "default_max_net_size": 100,
        "default_max_size": 100,
        "max_net_size": { "rb": 12 },
        "margin": { "rb": 0.14 }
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
    info->set_usemargin(1000.0);
    msg_t pos = {msg_t::POS_STS, &position};
    ts->recv(pos);
    ts->wait_idle();

    query_position_t duplicate;
    duplicate.set_succeed(true);
    auto* dup_info = duplicate.add_info();
    dup_info->set_contract("rb1705");
    dup_info->set_ydposition(5);
    msg_t dup_pos = {msg_t::POS_STS, &duplicate};
    ts->recv(dup_pos);
    ts->wait_idle();

    ts->reload_position();
    ts->wait_idle();

    query_position_t second;
    second.set_succeed(true);
    auto* second_info = second.add_info();
    second_info->set_contract("rb1705");
    second_info->set_ydposition(5);
    second_info->set_usemargin(1000.0);
    msg_t second_pos = {msg_t::POS_STS, &second};
    ts->recv(second_pos);
    ts->wait_idle();

    auto order = make_order("rb1705", 3, 100.0);
    msg_t msg = {msg_t::PLC_ORD, &order};
    ts->send(msg, strat);
    ts->wait_idle();

    REQUIRE(strat->results().size() == 1);
    REQUIRE(strat->results().back().status() == order_result_t::ACCEPT);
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
    ts->wait_idle();

    query_customercapital_t capital;
    capital.set_succeed(true);
    auto* cap_info = capital.add_info();
    cap_info->set_availablecapital(5000.0);
    msg_t cap = {msg_t::CUSCAP_STS, &capital};
    ts->recv(cap);
    ts->wait_idle();

    auto order = make_order("rb1705", 10, 100.0);
    msg_t msg = {msg_t::PLC_ORD, &order};
    ts->send(msg, strat);
    ts->wait_idle();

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
    ts->wait_idle();

    auto order = make_order("rb1705", 10, 100.0);
    msg_t msg = {msg_t::PLC_ORD, &order};
    ts->send(msg, strat);
    ts->wait_idle();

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
    ts->wait_idle();

    auto order = make_order("rb1705", 10, 100.0);
    msg_t msg = {msg_t::PLC_ORD, &order};
    ts->send(msg, strat);
    ts->wait_idle();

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
    ts->wait_idle();

    ts->reload_position();
    ts->wait_idle();

    query_customercapital_t second;
    second.set_succeed(true);
    auto* second_info = second.add_info();
    second_info->set_availablecapital(99999.0);
    msg_t second_cap = {msg_t::CUSCAP_STS, &second};
    ts->recv(second_cap);
    ts->wait_idle();

    auto order = make_order("rb1705", 10, 100.0);
    msg_t msg = {msg_t::PLC_ORD, &order};
    ts->send(msg, strat);
    ts->wait_idle();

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
    ts->wait_idle();

    ts->reload_position();
    ts->wait_idle();

    query_customercapital_t second;
    second.set_succeed(true);
    auto* second_info = second.add_info();
    second_info->set_availablecapital(2000.0);
    msg_t second_cap = {msg_t::CUSCAP_STS, &second};
    ts->recv(second_cap);
    ts->wait_idle();

    auto order = make_order("rb1705", 10, 100.0);
    msg_t msg = {msg_t::PLC_ORD, &order};
    ts->send(msg, strat);
    ts->wait_idle();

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
    int64_t inflight_on_accept = 0;
    int64_t position_on_fill = 0;
    send_receptor->on_result = [&](const order_result_t& result)
    {
        if (result.status() == order_result_t::ACCEPT)
        {
            inflight_on_accept = ts->strategy_inflight_volume("rb1705", send_receptor);
        }
        else if (result.status() == order_result_t::FILLED)
        {
            position_on_fill = ts->strategy_position("rb1705", send_receptor).volume;
        }
    };

    auto order = make_order("rb1705", 10, 100.0);
    msg_t msg = {msg_t::PLC_ORD, &order};
    ts->send(msg, send_receptor);
    ts->wait_idle();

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
    td->report(fill);
    ts->wait_idle();

    REQUIRE(send_receptor->results().size() == 2);
    REQUIRE(send_receptor->results().back().local_id() == strategy_local_id);
    REQUIRE(send_receptor->results().back().status() == order_result_t::FILLED);
    REQUIRE(inflight_on_accept == 10);
    REQUIRE(position_on_fill == 10);
    REQUIRE(ts->strategy_inflight_volume("rb1705", send_receptor) == 0);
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
    ts->wait_idle();

    order_result_t orphan_fill;
    orphan_fill.set_contract("rb1705");
    orphan_fill.set_local_id(4242);
    orphan_fill.set_status(order_result_t::FILLED);
    orphan_fill.set_done(true);
    orphan_fill.set_filled_volume(1);
    orphan_fill.set_remain_volume(0);
    ts->recv(msg_t{msg_t::ORD_STS, &orphan_fill});
    ts->wait_idle();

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
    ts->wait_idle();

    REQUIRE(strat->results().size() == 1);
    REQUIRE(strat->results().back().status() == order_result_t::ACCEPT);

    auto buy = make_order("rb1710", 5, 3600.0);
    msg_t buy_msg = {msg_t::PLC_ORD, &buy};
    ts->send(buy_msg, strat);
    ts->wait_idle();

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
    ts->wait_idle();

    REQUIRE(strat->results().size() == 1);
    REQUIRE(strat->results().back().status() == order_result_t::ACCEPT);

    auto buy = make_order("rb1705", 5, 3600.0);
    msg_t buy_msg = {msg_t::PLC_ORD, &buy};
    ts->send(buy_msg, strat);
    ts->wait_idle();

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
    ts->wait_idle();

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
    td->report(partial);
    ts->wait_idle();

    auto buy_after_partial = make_order("rb1705", 6, 3500.0);
    msg_t partial_msg = {msg_t::PLC_ORD, &buy_after_partial};
    ts->send(partial_msg, strat);
    ts->wait_idle();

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
    td->report(done);
    ts->wait_idle();

    auto buy_after_done = make_order("rb1705", 10, 3500.0);
    msg_t done_msg = {msg_t::PLC_ORD, &buy_after_done};
    ts->send(done_msg, strat);
    ts->wait_idle();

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
    ts->wait_idle();
    REQUIRE(strat->results().back().status() == order_result_t::ACCEPT);

    auto open_fill = make_fill(td->last_td_local_id(), "rb1705", 10, 100.0, place_order_t::OPEN);
    td->report(open_fill);
    ts->wait_idle();

    auto rejected_add = make_order("rb1705", 1, 100.0);
    msg_t rejected_add_msg = {msg_t::PLC_ORD, &rejected_add};
    ts->send(rejected_add_msg, strat);
    ts->wait_idle();
    REQUIRE(strat->results().back().status() == order_result_t::REJECT);
    REQUIRE(strat->results().back().reason() == order_result_t::EXCEED_MARGIN);

    auto close_order = make_order("rb1705", -5, 100.0);
    close_order.set_direction(place_order_t::CLOSE);
    msg_t close_msg = {msg_t::PLC_ORD, &close_order};
    ts->send(close_msg, strat);
    ts->wait_idle();
    REQUIRE(strat->results().back().status() == order_result_t::ACCEPT);
    REQUIRE(strat->results().back().direction() == place_order_t::CLOSE_TODAY);

    auto close_fill = make_fill(td->last_td_local_id(), "rb1705", -5, 100.0, place_order_t::CLOSE_TODAY);
    td->report(close_fill);
    ts->wait_idle();

    auto still_rejected = make_order("rb1705", 6, 100.0);
    msg_t still_rejected_msg = {msg_t::PLC_ORD, &still_rejected};
    ts->send(still_rejected_msg, strat);
    ts->wait_idle();
    REQUIRE(strat->results().back().status() == order_result_t::REJECT);
    REQUIRE(strat->results().back().reason() == order_result_t::EXCEED_MARGIN);

    auto accepted_add = make_order("rb1705", 5, 100.0);
    msg_t accepted_add_msg = {msg_t::PLC_ORD, &accepted_add};
    ts->send(accepted_add_msg, strat);
    ts->wait_idle();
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
    ts->wait_idle();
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
    td->report(cancelled);
    ts->wait_idle();

    auto second = make_order("rb1705", 10, 100.0);
    msg_t second_msg = {msg_t::PLC_ORD, &second};
    ts->send(second_msg, strat);
    ts->wait_idle();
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
    ts->wait_idle();

    auto open_order = make_order("rb1705", 10, 100.0);
    msg_t open_msg = {msg_t::PLC_ORD, &open_order};
    ts->send(open_msg, strat);
    ts->wait_idle();
    REQUIRE(strat->results().back().status() == order_result_t::ACCEPT);

    auto open_fill = make_fill(td->last_td_local_id(), "rb1705", 10, 100.0, place_order_t::OPEN);
    td->report(open_fill);
    ts->wait_idle();

    query_customercapital_t capital;
    capital.set_succeed(true);
    capital.add_info()->set_availablecapital(100.0);
    ts->recv(msg_t{msg_t::CUSCAP_STS, &capital});
    ts->wait_idle();

    auto close_order = make_order("rb1705", -5, 100.0);
    close_order.set_direction(place_order_t::CLOSE_TODAY);
    msg_t close_msg = {msg_t::PLC_ORD, &close_order};
    ts->send(close_msg, strat);
    ts->wait_idle();
    REQUIRE(strat->results().back().status() == order_result_t::ACCEPT);

    auto close_fill = make_fill(td->last_td_local_id(), "rb1705", -5, 100.0, place_order_t::CLOSE_TODAY);
    td->report(close_fill);
    ts->wait_idle();

    auto reopen = make_order("rb1705", 5, 100.0);
    msg_t reopen_msg = {msg_t::PLC_ORD, &reopen};
    ts->send(reopen_msg, strat);
    ts->wait_idle();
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
    ts->wait_idle();
    REQUIRE(handler->get_position().theo_position == 5);
    REQUIRE(handler->get_position().current_position == 0);

    auto fill = make_fill(td->last_td_local_id(), "rb1705", 5, 100.0, place_order_t::OPEN);
    td->report(fill);
    ts->wait_idle();
    REQUIRE(handler->get_position().current_position == 5);
    REQUIRE(handler->get_position().theo_position == 0);

    td->report(fill);
    ts->wait_idle();
    REQUIRE(handler->get_position().current_position == 5);
}

TEST_CASE("price limit rejects invalid prices without configured limits", "[trade][trade_server]")
{
    const price_limit_rule_t rule;
    decision_state_t state;
    ledger_view_t view;
    auto order = make_order("rb1705", 1, 100.0);
    const order_context_t context{ order, view };
    for (const double price : { 0.0, -1.0, std::numeric_limits<double>::infinity(),
            std::numeric_limits<double>::quiet_NaN() })
    {
        order.set_price(price);
        const auto decision = rule.check(context, state);
        REQUIRE_FALSE(decision.accept());
        REQUIRE(decision.reason() == order_result_t::EXCEED_PRICE_LIMIT);
    }
    order.set_price(100.0);
    REQUIRE(rule.check(context, state).accept());

    view.min_price = 90.0;
    view.max_price = 110.0;
    order.set_price(111.0);
    REQUIRE_FALSE(rule.check(context, state).accept());
}

TEST_CASE("unvalued configured positions and missing margin rates block new exposure", "[trade][margin]")
{
    config_t::init_conf();
    config_t::_load_conf("symbol", R"({"rb": {"contract": "rb1705", "multiplier": 19}})");
    const auto order = make_order("rb1705", 1, 100.0);
    order_ledger_t flat_ledger(true, risk_config_t::from_conf());
    REQUIRE(std::isfinite(estimate_margin(flat_ledger.view("rb1705"), order)));

    config_t::_load_conf("risk", R"({"total_margin": 3000, "margin": {"rb": 0.14}, "long_yesterday": {"rb1705": 10}})");
    order_ledger_t ledger(true, risk_config_t::from_conf());
    REQUIRE_FALSE(std::isfinite(estimate_margin(ledger.view("rb1705"), order)));

    query_position_t position;
    auto* info = position.add_info();
    info->set_contract("rb1705");
    info->set_ydposition(10);
    info->set_usemargin(2000.0);
    ledger.apply_position_snapshot(position);

    const auto valued = ledger.view("rb1705");
    REQUIRE(valued.pos.bought_yesterday == 10);
    REQUIRE(valued.total_margin_cost == Approx(2000.0));
    REQUIRE(estimate_margin(valued, order) == Approx(2266.0));

    config_t::_load_conf("risk", R"({"total_margin": 3000, "margin": {}})");
    ledger.reload_config(risk_config_t::from_conf());
    REQUIRE_FALSE(std::isfinite(estimate_margin(ledger.view("rb1705"), order)));
}

TEST_CASE("GFD strategy and trade ledger agree after late fill at a different price", "[trade][position]")
{
    config_t::init_conf();
    auto td = make_shared<recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto pm = make_shared<ploutus::pricer::strategy::position_monitor_t>(
        "rb1705", "fixed", 0.0, 1.0, 19.0);
    auto handler = make_shared<ploutus::pricer::strategy::order_handler_t>(
        "rb1705", "local_position", 1.0, pm, ts, nullptr);
    handler->gfd_limit_order(12345, 3, 110.0);
    ts->wait_idle();

    auto report = make_fill(td->last_td_local_id(), "rb1705", 1, 100.0, place_order_t::OPEN);
    report.set_time_condition(place_order_t::GFD);
    report.set_target_vo(3);
    report.set_target_px(110.0);
    report.set_remain_volume(2);
    report.set_status(order_result_t::PARTIAL);
    report.set_done(false);
    td->report(report);
    ts->wait_idle();

    auto duplicate = report;
    duplicate.set_timestamp(42);
    td->report(duplicate);
    ts->wait_idle();
    REQUIRE(handler->get_position().current_position == 1);
    REQUIRE(handler->get_position().theo_position == 2);
    REQUIRE(ts->strategy_position("rb1705", handler).volume == 1);

    auto rejected_cancel = report;
    rejected_cancel.set_status(order_result_t::CANCEL_REJECTED);
    rejected_cancel.set_filled_volume(0);
    td->report(rejected_cancel);
    ts->wait_idle();
    REQUIRE(handler->get_position().current_position == 1);
    REQUIRE(ts->strategy_inflight_volume("rb1705", handler) == 2);

    report.set_volume(0);
    report.set_cancel(1);
    report.set_cancel_volume(1);
    report.set_remain_volume(1);
    td->report(report);
    ts->wait_idle();
    REQUIRE(handler->get_position().theo_position == 1);
    REQUIRE(ts->strategy_inflight_volume("rb1705", handler) == 1);

    report.set_volume(1);
    report.set_cancel(0);
    report.set_filled_volume(2);
    report.set_remain_volume(0);
    report.set_price(110.0);
    report.set_avg_filled_px(105.0);
    report.set_done(true);
    td->report(report);
    ts->wait_idle();

    REQUIRE(handler->get_position().current_position == 2);
    REQUIRE(handler->get_position().theo_position == 0);
    REQUIRE(handler->get_position().avg_filled_price == 105.0);
    REQUIRE(ts->strategy_position("rb1705", handler).avg_filled_price == 105.0);
    REQUIRE(ts->strategy_inflight_volume("rb1705", handler) == 0);
}

TEST_CASE("order ledger reconciles strategy owned positions and ignores duplicate fills", "[trade][reconciliation]")
{
    config_t::init_conf();
    order_ledger_t ledger(true, risk_config_t::from_conf());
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
    REQUIRE(ledger.apply_report(1, first_fill).has_value());
    REQUIRE(ledger.strategy_position(first_owner, "rb1705").volume == 5);
    REQUIRE(ledger.strategy_position(second_owner, "rb1705").volume == 0);

    place(2, second_owner, 3);
    const auto second_fill = make_fill(2, "rb1705", 3, 100.0, place_order_t::OPEN);
    REQUIRE(ledger.apply_report(2, second_fill).has_value());
    REQUIRE(ledger.view("rb1705").pos.bought == 8);
    REQUIRE(ledger.strategy_position(first_owner, "rb1705").volume == 5);
    REQUIRE(ledger.strategy_position(second_owner, "rb1705").volume == 3);

    REQUIRE(ledger.apply_report(1, first_fill).has_value());
    REQUIRE(ledger.view("rb1705").pos.bought == 8);
    REQUIRE(ledger.strategy_position(first_owner, "rb1705").volume == 5);

    auto inconsistent = first_fill;
    inconsistent.set_filled_volume(6);
    REQUIRE_FALSE(ledger.apply_report(1, inconsistent).has_value());
    REQUIRE(ledger.view("rb1705").pos.bought == 8);

    REQUIRE(ledger.bind_ids(101, 1));
    REQUIRE(ledger.bind_ids(101, 1));          // 同一对再绑只核对
    REQUIRE_FALSE(ledger.bind_ids(101, 2));    // Td 单号已属于别的单
    REQUIRE_FALSE(ledger.bind_ids(102, 1));    // 本单已绑定别的 Td 单号
    uint64_t td_id = 0;
    REQUIRE(ledger.find_td_id(1, td_id));
    REQUIRE(td_id == 101);
    REQUIRE_FALSE(ledger.find_td_id(2, td_id));
    ledger.remove_order(1);
    REQUIRE_FALSE(ledger.has_order(1));
    REQUIRE(ledger.has_order(2));
    REQUIRE_FALSE(ledger.find_td_id(1, td_id));
    REQUIRE(ledger.bind_ids(101, 2));          // 完结后单号映射一并清掉
}

TEST_CASE("order ledger closes and reverses strategy owned positions correctly", "[trade][reconciliation]")
{
    config_t::init_conf();
    order_ledger_t ledger(true, risk_config_t::from_conf());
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
    REQUIRE(ledger.apply_report(1, make_fill(1, "rb1705", 5, 100.0, place_order_t::OPEN)).has_value());
    place(2, first_owner, -2);
    REQUIRE(ledger.apply_report(2, make_fill(2, "rb1705", -2, 101.0, place_order_t::OPEN)).has_value());

    auto first_position = ledger.strategy_position(first_owner, "rb1705");
    REQUIRE(first_position.volume == 3);
    REQUIRE(first_position.avg_filled_price == 100.0);

    place(3, second_owner, 5);
    REQUIRE(ledger.apply_report(3, make_fill(3, "rb1705", 5, 100.0, place_order_t::OPEN)).has_value());
    place(4, second_owner, -5);
    REQUIRE(ledger.apply_report(4, make_fill(4, "rb1705", -5, 102.0, place_order_t::OPEN)).has_value());

    const auto second_position = ledger.strategy_position(second_owner, "rb1705");
    REQUIRE(second_position.volume == 0);
    REQUIRE(std::isnan(second_position.avg_filled_price));

    place(5, third_owner, 5);
    REQUIRE(ledger.apply_report(5, make_fill(5, "rb1705", 5, 100.0, place_order_t::OPEN)).has_value());
    place(6, third_owner, -8);
    REQUIRE(ledger.apply_report(6, make_fill(6, "rb1705", -8, 103.0, place_order_t::OPEN)).has_value());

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

    order_ledger_t ledger(true, risk_config_t::from_conf());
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
    ledger.apply_report(1, fill);
    REQUIRE(ledger.view("rb1705").total_margin_cost == Approx(2660.0));

    query_customercapital_t capital;
    capital.set_succeed(true);
    capital.add_info()->set_availablecapital(100.0);
    ledger.apply_capital_snapshot(capital);
    REQUIRE(ledger.view("rb1705").margin_budget == Approx(2760.0));
}

TEST_CASE("margin reserves each open order and values positions independently of close orders", "[trade][margin]")
{
    config_t::init_conf();
    config_t::_load_conf("risk", R"({"total_margin": 3000, "margin": {"rb": 0.14}})");
    order_ledger_t ledger(true, risk_config_t::from_conf());
    const auto check_margin = [&](double notional)
    {
        const auto view = ledger.view("rb1705");
        REQUIRE(view.total_margin_cost == Approx(notional * view.margin_rate * view.multiplier));
    };
    const auto place = [&](uint64_t id, int64_t volume, double price, place_order_t::direction_t direction)
    {
        const auto order = make_order("rb1705", volume, price);
        auto initial = make_fill(id, "rb1705", volume, price, direction);
        initial.set_status(order_result_t::NEW);
        initial.set_done(false);
        initial.set_volume(0);
        initial.set_filled_volume(0);
        initial.set_remain_volume(volume);
        ledger.place(id, decision_t(direction), order, initial);
    };
    const auto cancel = [&](uint64_t id, int64_t volume, int64_t filled, place_order_t::direction_t direction)
    {
        auto result = make_fill(id, "rb1705", filled, 100.0, direction);
        result.set_status(order_result_t::CANCEL);
        result.set_cancel_volume(volume);
        result.set_volume(0);
        REQUIRE(ledger.apply_report(id, result).has_value());
    };

    place(1, 2, 100.0, place_order_t::OPEN);
    const auto view = ledger.view("rb1705");
    const auto next = make_order("rb1705", 3, 200.0);
    const double projected = estimate_margin(view, next);
    place(2, 3, 200.0, place_order_t::OPEN);
    REQUIRE(ledger.view("rb1705").total_margin_cost == Approx(projected));
    check_margin(800.0);

    auto partial = make_fill(1, "rb1705", 1, 90.0, place_order_t::OPEN);
    partial.set_status(order_result_t::PARTIAL);
    partial.set_done(false);
    partial.set_remain_volume(1);
    REQUIRE(ledger.apply_report(1, partial).has_value());
    check_margin(800.0);
    cancel(2, 3, 0, place_order_t::OPEN);
    check_margin(200.0);
    cancel(1, 1, 1, place_order_t::OPEN);
    check_margin(100.0);

    place(3, -1, 80.0, place_order_t::CLOSE_TODAY);
    check_margin(100.0);
    cancel(3, -1, 0, place_order_t::CLOSE_TODAY);
    check_margin(100.0);
    place(4, -1, 80.0, place_order_t::CLOSE_TODAY);
    REQUIRE(ledger.apply_report(4, make_fill(4, "rb1705", -1, 80.0, place_order_t::CLOSE_TODAY)).has_value());
    check_margin(0.0);
}

TEST_CASE("a smaller opposite position still needs margin at its own price", "[trade][margin]")
{
    ledger_view_t view;
    view.pos.bought = 10;
    view.pos.long_margin = 1400.0;
    view.pos.margin_cost = view.total_margin_cost = 1400.0;
    view.margin_rate = 0.14;
    view.multiplier = 10.0;
    view.margin_budget = 1400.0;
    auto order = make_order("rb1705", -3, 300.0);
    const order_context_t context{ order, view };
    const margin_rule_t rule;
    decision_state_t state;
    REQUIRE(estimate_margin(view, order) == Approx(1400.0));
    REQUIRE(rule.check(context, state).accept());

    order.set_volume(-5);
    REQUIRE(estimate_margin(view, order) == Approx(2100.0));
    REQUIRE_FALSE(rule.check(context, state).accept());
}

TEST_CASE("broker position margin is summed separately and refreshed as a snapshot", "[trade][margin]")
{
    config_t::init_conf();
    order_ledger_t ledger(true, risk_config_t::from_conf());
    query_position_t position;
    auto* yesterday_long = position.add_info();
    yesterday_long->set_contract("rb1705");
    yesterday_long->set_position(10);
    yesterday_long->set_usemargin(1400.0);
    auto* today_long = position.add_info();
    today_long->set_contract("rb1705");
    today_long->set_position(2);
    today_long->set_todayposition(2);
    today_long->set_usemargin(250.0);
    auto* short_row = position.add_info();
    short_row->set_contract("rb1705");
    short_row->set_position(-5);
    short_row->set_usemargin(1000.0);
    short_row->set_frozonmargin(300.0);

    ledger.apply_position_snapshot(position);
    ledger.apply_position_snapshot(position);
    const auto view = ledger.view("rb1705");
    REQUIRE(view.pos.long_margin == Approx(1650.0));
    REQUIRE(view.pos.short_margin == Approx(1000.0));
    REQUIRE(view.pos.bought + view.pos.bought_yesterday == 12);
    REQUIRE(view.total_margin_cost == Approx(1650.0));
}

TEST_CASE("net position limits cover either side filling first", "[trade][trade_server]")
{
    ledger_view_t view;
    view.max_net_size = 5;
    view.pos.buying = 5;
    view.pos.shorting = -5;
    auto order = make_order("rb1705", 1, 100.0);
    const order_context_t context{ order, view };
    decision_state_t state;
    const max_size_rule_t rule;
    REQUIRE_FALSE(rule.check(context, state).accept());

    order.set_volume(-1);
    REQUIRE_FALSE(rule.check(context, state).accept());
    view.pos.shorting = -4;
    REQUIRE(rule.check(context, state).accept());
}

TEST_CASE("explicit close selects and validates an available position bucket", "[trade][trade_server]")
{
    ledger_view_t view;
    view.close_policy = close_policy_t::as_requested;
    view.pos.bought_yesterday = 2;
    view.pos.bought = 4;
    auto order = make_order("rb1705", -3, 100.0);
    order.set_direction(place_order_t::CLOSE);
    const order_context_t context{ order, view };
    decision_state_t state;
    const direction_rule_t rule;
    REQUIRE(rule.check(context, state).accept());
    REQUIRE(state.direction == place_order_t::CLOSE_TODAY);

    // 昨仓 2、今仓剩 2 都不够 3 手：CLOSE 拆成平昨 2 手 + 平今 1 手（拆单见 order_split_test.cpp）
    view.pos.selling = -2;
    REQUIRE(rule.check(context, state).accept());
    REQUIRE(state.legs.size() == 2);
    REQUIRE(state.legs[0].direction == place_order_t::CLOSE_YESTERDAY);
    REQUIRE(state.legs[0].volume == -2);
    REQUIRE(state.legs[1].direction == place_order_t::CLOSE_TODAY);
    REQUIRE(state.legs[1].volume == -1);
    order.set_direction(place_order_t::CLOSE_YESTERDAY);
    REQUIRE_FALSE(rule.check(context, state).accept());
    order.set_volume(-2);
    REQUIRE(rule.check(context, state).accept());
    REQUIRE(state.direction == place_order_t::CLOSE_YESTERDAY);

    order.set_direction(place_order_t::CLOSE_TODAY);
    view.allow_close_today = false;
    REQUIRE_FALSE(rule.check(context, state).accept());
}

TEST_CASE("invalid terminal reports leave the order and its reservation active", "[trade][trade_server]")
{
    config_t::init_conf();
    auto td = make_shared<recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto receptor = make_shared<strategy_collector_t>();
    auto order = make_order("rb1705", 5, 100.0);
    msg_t request = { msg_t::PLC_ORD, &order };
    ts->send(request, receptor);
    ts->wait_idle();
    REQUIRE(receptor->results().size() == 1);

    auto report = make_fill(td->last_td_local_id(), "rb1705", 2, 100.0, place_order_t::OPEN);
    report.set_target_vo(5);
    report.set_status(order_result_t::PARTIAL);
    report.set_remain_volume(3);
    td->report(report);
    ts->wait_idle();
    REQUIRE(receptor->results().size() == 1);
    REQUIRE(ts->strategy_inflight_volume("rb1705", receptor) == 5);

    report.set_remain_volume(0);
    td->report(report);
    ts->wait_idle();
    REQUIRE(receptor->results().size() == 1);
    REQUIRE(ts->strategy_inflight_volume("rb1705", receptor) == 5);

    report.set_volume(0);
    report.set_cancel_volume(3);
    td->report(report);
    ts->wait_idle();
    REQUIRE(receptor->results().size() == 2);
    REQUIRE(receptor->results().back().done());
    REQUIRE(receptor->results().back().volume() == 2);
    REQUIRE(receptor->results().back().cancel() == 3);
    REQUIRE(ts->strategy_inflight_volume("rb1705", receptor) == 0);
    REQUIRE(ts->strategy_position("rb1705", receptor).volume == 2);
}

namespace
{
    // 能向柜台查单的 Td：查单时回测试预设的柜台权威状态
    class reconciling_td_t final : public sender_i, public order_recovery_i
    {
        public:
            static constexpr uint64_t k_td_id = 41;

            void send(msg_t& request, shared_ptr<receptor_i> receptor) override
            {
                if (request.type != msg_t::PLC_ORD) return;

                const auto& place = *static_cast<const place_order_t*>(request.buf);
                recipient = receptor;
                order_result_t result;
                result.set_contract(place.contract());
                result.set_local_id(k_td_id);
                result.set_broker_session("session-r");
                result.set_status(order_result_t::NEW);
                result.set_done(false);
                result.set_direction(place.direction());
                result.set_time_condition(place.time_condition());
                result.set_price(place.price());
                result.set_target_px(place.price());
                result.set_target_vo(place.volume());
                result.set_remain_volume(place.volume());
                result.set_filled_volume(0);
                result.set_cancel_volume(0);
                receptor->recv(msg_t{msg_t::ORD_STS, &result});
                result.set_status(order_result_t::ACCEPT);
                result.set_cancel_ready(true);
                receptor->recv(msg_t{msg_t::ORD_STS, &result});
            }

            void reconcile_order(uint64_t td_id, const string& session, const string& contract,
                                 const shared_ptr<receptor_i>& receptor) override
            {
                ++queries;
                if (answer && td_id == k_td_id && session == "session-r" && contract == answer->contract())
                {
                    auto copy = *answer;
                    receptor->recv(msg_t{msg_t::ORD_STS, &copy});
                }
            }

            void push(order_result_t report)
            {
                recipient->recv(msg_t{msg_t::ORD_STS, &report});
            }

            std::atomic<unsigned> queries{0};
            std::optional<order_result_t> answer;   // 下发错误回报之前设好，之后只在 Ts 工作线程读
            shared_ptr<receptor_i> recipient;
    };

    order_result_t gfd_report(uint64_t td_id, order_result_t::status_t status, bool done,
        int64_t target, int64_t filled, int64_t cancel, int64_t remain)
    {
        auto report = make_fill(td_id, "rb1705", filled, 100.0, place_order_t::OPEN);
        report.set_time_condition(place_order_t::GFD);
        report.set_status(status);
        report.set_done(done);
        report.set_target_vo(target);
        report.set_cancel_volume(cancel);
        report.set_remain_volume(remain);
        report.set_broker_session("session-r");
        return report;
    }

    // Ts 的对账由工作线程定时触发，wait_idle 返回后仍可能有回报进来：收集与读取都要加锁
    class locked_collector_t final : public receptor_i
    {
        public:
            void recv(const msg_t& msg) override
            {
                if (msg.type == msg_t::ORD_STS)
                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    results_.push_back(*static_cast<const order_result_t*>(msg.buf));
                    changed_.notify_all();
                }
            }

            // 等到至少 count 条回报，返回其副本；超时返回空
            vector<order_result_t> wait_for(size_t count)
            {
                std::unique_lock<std::mutex> lock(mutex_);
                if (!changed_.wait_for(lock, std::chrono::seconds(10), [&] { return results_.size() >= count; }))
                {
                    return {};
                }
                return results_;
            }

        private:
            std::mutex mutex_;
            std::condition_variable changed_;
            vector<order_result_t> results_;
    };
}

TEST_CASE("trade_server queries the broker when a terminal report does not add up", "[trade][trade_server][reconcile]")
{
    config_t::init_conf();
    auto td = make_shared<reconciling_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto strat = make_shared<locked_collector_t>();
    auto order = make_order("rb1705", 5, 100.0);
    order.set_time_condition(place_order_t::GFD);
    msg_t request = {msg_t::PLC_ORD, &order};
    ts->send(request, strat);
    const auto accepted = strat->wait_for(1);
    REQUIRE(accepted.size() == 1);
    REQUIRE(accepted.back().status() == order_result_t::ACCEPT);

    // 柜台查单的权威结果：成交 2、撤 3
    td->answer = gfd_report(reconciling_td_t::k_td_id, order_result_t::CANCEL, true, 5, 2, 3, 0);

    // 推来的终态回报撤单量没填、剩余量还挂着：拒收，订单和占用都留着，随即向柜台查单
    td->push(gfd_report(reconciling_td_t::k_td_id, order_result_t::CANCEL, true, 5, 2, 0, 3));

    const auto results = strat->wait_for(2);
    REQUIRE(results.size() == 2);
    REQUIRE(td->queries.load() >= 1);
    const auto& done = results.back();
    REQUIRE(done.done());
    REQUIRE(done.status() == order_result_t::CANCEL);
    REQUIRE(done.volume() == 2);
    REQUIRE(done.cancel() == 3);
    REQUIRE(ts->strategy_inflight_volume("rb1705", strat) == 0);
    REQUIRE(ts->strategy_position("rb1705", strat).volume == 2);
    REQUIRE(ts->unresolved_orders().empty());
}

TEST_CASE("operator can force-complete an order stuck on an inconsistent terminal report", "[trade][trade_server][reconcile]")
{
    config_t::init_conf();
    auto td = make_shared<recording_td_t>();   // 不支持查单：只能人工结单
    auto ts = trade_server_t::new_trade_server(td);
    auto strat = make_shared<strategy_collector_t>();
    auto order = make_order("rb1705", 5, 100.0);
    order.set_time_condition(place_order_t::GFD);
    msg_t request = {msg_t::PLC_ORD, &order};
    ts->send(request, strat);
    ts->wait_idle();
    REQUIRE(strat->results().size() == 1);
    const uint64_t ts_id = strat->results().back().local_id();
    const uint64_t td_id = td->last_td_local_id();

    auto partial = gfd_report(td_id, order_result_t::PARTIAL, false, 5, 2, 0, 3);
    td->report(partial);
    auto sloppy = gfd_report(td_id, order_result_t::CANCEL, true, 5, 2, 0, 3);
    td->report(sloppy);
    ts->wait_idle();
    REQUIRE(strat->results().size() == 2);
    REQUIRE_FALSE(strat->results().back().done());
    REQUIRE(ts->strategy_inflight_volume("rb1705", strat) == 3);

    const auto unresolved = ts->unresolved_orders();
    REQUIRE(unresolved.size() == 1);
    REQUIRE(unresolved[0].ts_id == ts_id);
    REQUIRE(unresolved[0].contract == "rb1705");
    REQUIRE(unresolved[0].original == 5);
    REQUIRE(unresolved[0].known_filled == 2);
    REQUIRE(unresolved[0].known_canceled == 0);
    REQUIRE(unresolved[0].rejected_report.status() == order_result_t::CANCEL);
    REQUIRE(unresolved[0].rejected_report.remain_volume() == 3);

    REQUIRE_FALSE(ts->force_complete_order(ts_id, 1));         // 少于已确认的成交
    REQUIRE_FALSE(ts->force_complete_order(ts_id, 6));         // 超过委托量
    REQUIRE_FALSE(ts->force_complete_order(ts_id, 3));         // 多出成交却没给均价
    REQUIRE_FALSE(ts->force_complete_order(ts_id + 1000, 2));  // 没有这张单
    REQUIRE(strat->results().size() == 2);
    REQUIRE(ts->unresolved_orders().size() == 1);

    SECTION("柜台确认只成交了已知的 2 手")
    {
        REQUIRE(ts->force_complete_order(ts_id, 2));
        ts->wait_idle();
        REQUIRE(strat->results().size() == 3);
        const auto& done = strat->results().back();
        REQUIRE(done.done());
        REQUIRE(done.status() == order_result_t::CANCEL);
        REQUIRE(done.filled_volume() == 2);
        REQUIRE(done.volume() == 0);
        REQUIRE(done.cancel() == 3);
        REQUIRE(ts->strategy_inflight_volume("rb1705", strat) == 0);
        REQUIRE(ts->strategy_position("rb1705", strat).volume == 2);
    }

    SECTION("柜台确认其实成交了 5 手")
    {
        REQUIRE(ts->force_complete_order(ts_id, 5, 100.0));
        ts->wait_idle();
        REQUIRE(strat->results().size() == 3);
        const auto& done = strat->results().back();
        REQUIRE(done.done());
        REQUIRE(done.status() == order_result_t::FILLED);
        REQUIRE(done.filled_volume() == 5);
        REQUIRE(done.volume() == 3);
        REQUIRE(done.cancel() == 0);
        REQUIRE(ts->strategy_inflight_volume("rb1705", strat) == 0);
        REQUIRE(ts->strategy_position("rb1705", strat).volume == 5);
    }

    REQUIRE(ts->unresolved_orders().empty());
    REQUIRE_FALSE(ts->force_complete_order(ts_id, 2));   // 已结单
}

TEST_CASE("trade_server books td_rander rejects and frees the reservation", "[trade][trade_server][td_rander]")
{
    config_t::init_conf();
    auto td = make_shared<ploutus::exchange::td_rander_t>(12345, 1.0, 1.0);
    auto ts = trade_server_t::new_trade_server(td);
    auto strat = make_shared<strategy_collector_t>();
    auto order = make_order("rb1705", 4, 100.0);
    msg_t request = {msg_t::PLC_ORD, &order};
    ts->send(request, strat);
    ts->wait_idle();

    REQUIRE(strat->results().size() == 1);
    const auto& rejected = strat->results().back();
    REQUIRE(rejected.status() == order_result_t::REJECT);
    REQUIRE(rejected.done());
    REQUIRE(rejected.cancel() == 4);
    REQUIRE(ts->strategy_inflight_volume("rb1705", strat) == 0);
    REQUIRE(ts->unresolved_orders().empty());
}

TEST_CASE("self trader routes accepted and terminal reports through a real trade server", "[trade][self_trade]")
{
    config_t::init_conf();
    auto td = make_shared<recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto self_trader = make_shared<self_trader_t>(ts);
    auto receptor = make_shared<strategy_collector_t>();
    ploutus::types::market_data_t market_data;
    market_data.timestamps.exchange = 2;
    self_trader->recv(msg_t{ msg_t::ACK_MKT, &market_data });

    auto order = make_order("rb1705", 5, 100.0);
    order.set_timestamp(1);
    msg_t request = { msg_t::PLC_ORD, &order };
    self_trader->send(request, receptor);
    REQUIRE(receptor->results().size() == 1);
    const auto local_id = receptor->results().front().local_id();
    self_trader->recv(msg_t{ msg_t::PUB_MKT, nullptr });
    ts->wait_idle();
    REQUIRE(receptor->results().size() == 2);
    REQUIRE(receptor->results().back().status() == order_result_t::ACCEPT);
    REQUIRE(receptor->results().back().local_id() == local_id);

    cancel_order_t cancel;
    cancel.set_local_id(local_id);
    msg_t cancel_request = { msg_t::ABT_ORD, &cancel };
    auto stranger = make_shared<strategy_collector_t>();
    self_trader->send(cancel_request, stranger);
    ts->wait_idle();
    REQUIRE_FALSE(td->cancel_seen());
    REQUIRE(stranger->results().size() == 1);
    self_trader->send(cancel_request, receptor);
    ts->wait_idle();
    REQUIRE(td->cancel_seen());
    REQUIRE(td->last_cancel_local_id() == td->last_td_local_id());

    auto fill = make_fill(td->last_td_local_id(), "rb1705", 5, 100.0, place_order_t::OPEN);
    td->report(fill);
    ts->wait_idle();
    REQUIRE(receptor->results().size() == 3);
    REQUIRE(receptor->results().back().status() == order_result_t::FILLED);
    REQUIRE(receptor->results().back().local_id() == local_id);
    REQUIRE(ts->strategy_position("rb1705", self_trader).volume == 5);

    order.set_price(-1.0);
    self_trader->send(request, receptor);
    const auto rejected_local_id = receptor->results().back().local_id();
    self_trader->recv(msg_t{ msg_t::PUB_MKT, nullptr });
    ts->wait_idle();
    REQUIRE(receptor->results().size() == 5);
    REQUIRE(receptor->results().back().status() == order_result_t::REJECT);
    REQUIRE(receptor->results().back().local_id() == rejected_local_id);
}

TEST_CASE("self trader preserves fill and cancel deltas on the same terminal report", "[trade][self_trade]")
{
    config_t::init_conf();
    auto td = make_shared<recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto self_trader = make_shared<self_trader_t>(ts);
    auto buyer = make_shared<strategy_collector_t>();
    auto seller = make_shared<strategy_collector_t>();
    ploutus::types::market_data_t market_data;
    market_data.timestamps.exchange = 2;
    self_trader->recv(msg_t{ msg_t::ACK_MKT, &market_data });

    auto buy = make_order("rb1705", 5, 100.0);
    buy.set_timestamp(1);
    buy.set_time_condition(place_order_t::GFD);
    auto sell = make_order("rb1705", -2, 90.0);
    sell.set_timestamp(1);
    msg_t buy_request = { msg_t::PLC_ORD, &buy };
    msg_t sell_request = { msg_t::PLC_ORD, &sell };
    self_trader->send(buy_request, buyer);
    self_trader->send(sell_request, seller);
    self_trader->recv(msg_t{ msg_t::PUB_MKT, nullptr });
    ts->wait_idle();

    REQUIRE(buyer->results().back().filled_volume() == 2);
    REQUIRE(buyer->results().back().remain_volume() == 3);
    REQUIRE(seller->results().back().done());

    auto report = make_fill(td->last_td_local_id(), "rb1705", 1, 99.0, place_order_t::OPEN);
    report.set_time_condition(place_order_t::GFD);
    report.set_target_vo(3);
    report.set_target_px(100.0);
    report.set_status(order_result_t::PARTIAL);
    report.set_cancel_volume(2);
    td->report(report);
    ts->wait_idle();

    const auto& result = buyer->results().back();
    REQUIRE(result.done());
    REQUIRE(result.volume() == 1);
    REQUIRE(result.cancel() == 2);
    REQUIRE(result.price() == 99.0);
    REQUIRE(result.filled_volume() == 3);
    REQUIRE(result.cancel_volume() == 2);
    REQUIRE(result.remain_volume() == 0);
    REQUIRE(result.avg_filled_px() == Approx((95.0 * 2 + 99.0) / 3));
}

namespace
{
    // 支持外部委托推送的 fake 柜台：下单行为同 recording_td_t
    class external_td_t final : public sender_i, public external_order_source_i
    {
        public:
            void send(msg_t& req, shared_ptr<receptor_i> receptor) override
            {
                inner.send(req, receptor);
            }

            void set_external_order_receptor(const shared_ptr<receptor_i>& receptor) override
            {
                listener_ = receptor;
            }

            void push_external(const string& contract, const string& exchange_id, const double price,
                const int64_t remain, const bool done)
            {
                order_result_t result;
                result.set_contract(contract);
                result.set_exchange_id(exchange_id);
                result.set_target_px(price);
                result.set_target_vo(remain);
                result.set_remain_volume(remain);
                result.set_filled_volume(0);
                result.set_cancel_volume(0);
                result.set_done(done);
                auto listener = listener_.lock();
                REQUIRE(listener);
                listener->recv(msg_t{msg_t::ORD_STS, &result});
            }

            recording_td_t inner;

        private:
            weak_ptr<receptor_i> listener_;
    };

    query_placeorder_t::info_t* add_open_order(query_placeorder_t& orders, const string& contract,
        const string& exchange_id, const double price, const int64_t remain, const bool done)
    {
        auto* info = orders.add_info();
        info->set_contract(contract);
        info->set_exchange_id(exchange_id);
        info->set_target_px(price);
        info->set_target_vo(remain);
        info->set_remain_volume(remain);
        info->set_done(done);
        return info;
    }

    order_result_t::status_t place_and_wait(const shared_ptr<trade_server_t>& ts,
        const shared_ptr<strategy_collector_t>& strat, const string& contract, const int64_t volume, const double price)
    {
        auto order = make_order(contract, volume, price);
        msg_t request = {msg_t::PLC_ORD, &order};
        ts->send(request, strat);
        ts->wait_idle();
        return strat->results().back().status();
    }
}

TEST_CASE("self trade check sees live external orders pushed by Td", "[trade][trade_server][self_trade]")
{
    config_t::init_conf();
    auto td = make_shared<external_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto strat = make_shared<strategy_collector_t>();

    // 其他终端在 3500 挂了买单
    td->push_external("rb1705", "E1", 3500.0, 2, false);
    ts->wait_idle();

    REQUIRE(place_and_wait(ts, strat, "rb1705", -1, 3500.0) == order_result_t::REJECT);
    REQUIRE(strat->results().back().reason() == order_result_t::SELF_TRADE);

    // 低于外部卖价的买单、其他合约不受影响
    REQUIRE(place_and_wait(ts, strat, "rb1705", -1, 3501.0) == order_result_t::ACCEPT);
    REQUIRE(place_and_wait(ts, strat, "rb1710", -1, 3400.0) == order_result_t::ACCEPT);

    // 外部买单撤掉后可以卖
    td->push_external("rb1705", "E1", 3500.0, 0, true);
    ts->wait_idle();
    REQUIRE(place_and_wait(ts, strat, "rb1705", -1, 3500.0) == order_result_t::ACCEPT);
}

TEST_CASE("init_query loads open orders after capital for the self trade check", "[trade][trade_server][self_trade]")
{
    config_t::init_conf();
    auto td = make_shared<external_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto strat = make_shared<strategy_collector_t>();

    ts->init_query();
    ts->wait_idle();

    query_position_t position;
    position.set_succeed(true);
    msg_t pos = {msg_t::POS_STS, &position};
    ts->recv(pos);
    ts->wait_idle();

    query_customercapital_t capital;
    capital.set_succeed(true);
    msg_t cap = {msg_t::CUSCAP_STS, &capital};
    ts->recv(cap);
    ts->wait_idle();

    const auto& kinds = td->inner.query_kinds();
    REQUIRE(kinds.size() == 3);
    REQUIRE(kinds[2] == query_order_t::PLACEORDER);

    query_placeorder_t orders;
    orders.set_succeed(true);
    add_open_order(orders, "rb1705", "S1", 3400.0, -3, false);  // 上次运行留下的卖单
    add_open_order(orders, "rb1705", "S2", 3300.0, -3, true);   // 已完结，不算
    add_open_order(orders, "rb1705", "S3", 3200.0, -3, false);  // 快照到达前已收到撤单回报
    td->push_external("rb1705", "S3", 3200.0, 0, true);
    msg_t open = {msg_t::PLCORD_STS, &orders};
    ts->recv(open);
    ts->wait_idle();

    REQUIRE(place_and_wait(ts, strat, "rb1705", 1, 3400.0) == order_result_t::REJECT);
    REQUIRE(strat->results().back().reason() == order_result_t::SELF_TRADE);
    REQUIRE(place_and_wait(ts, strat, "rb1705", 1, 3399.0) == order_result_t::ACCEPT);
}

TEST_CASE("own order captured by the open orders snapshot is not treated as external", "[trade][trade_server][self_trade]")
{
    config_t::init_conf();
    auto td = make_shared<external_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto strat = make_shared<strategy_collector_t>();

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

    REQUIRE(place_and_wait(ts, strat, "rb1705", -5, 3500.0) == order_result_t::ACCEPT);
    const uint64_t td_id = td->inner.last_td_local_id();

    // 快照把本 Ts 的卖单当成外部挂单收进来
    query_placeorder_t orders;
    orders.set_succeed(true);
    add_open_order(orders, "rb1705", "OWN1", 3500.0, -5, false);
    msg_t open = {msg_t::PLCORD_STS, &orders};
    ts->recv(open);
    ts->wait_idle();

    // 本单撤单回报带上交易所编号，外部挂单簿里的同一笔随之失效
    order_result_t canceled;
    canceled.set_local_id(td_id);
    canceled.set_exchange_id("OWN1");
    canceled.set_contract("rb1705");
    canceled.set_status(order_result_t::CANCEL);
    canceled.set_done(true);
    canceled.set_direction(place_order_t::OPEN);
    canceled.set_time_condition(place_order_t::IOC);
    canceled.set_price(3500.0);
    canceled.set_volume(0);
    canceled.set_cancel(-5);
    canceled.set_filled_volume(0);
    canceled.set_cancel_volume(-5);
    canceled.set_remain_volume(0);
    canceled.set_target_px(3500.0);
    canceled.set_target_vo(-5);
    td->inner.report(canceled);
    ts->wait_idle();
    REQUIRE(strat->results().back().status() == order_result_t::CANCEL);

    REQUIRE(place_and_wait(ts, strat, "rb1705", 5, 3500.0) == order_result_t::ACCEPT);
}

// 2026-12-11 夜盘：risk.conf 里 short_yesterday 写成 +2（空头应 ≤ 0），CTP 账户实际没有持仓。
// 该合约空头保证金一直未知，保证金估算为无穷大，买卖两边的开仓都被拒成 EXCEED_MARGIN；删掉持仓段后恢复正常。
TEST_CASE("trade_server rejects opens while risk.conf positions do not match CTP", "[trade][trade_server]")
{
    const auto reject_reason = [](const char* risk, const int64_t volume, const double price)
    {
        config_t::init_conf();
        config_t::_load_conf("risk", risk);
        auto td = make_shared<recording_td_t>();
        auto ts = trade_server_t::new_trade_server(td);
        auto strat = make_shared<strategy_collector_t>();

        query_position_t position;   // CTP：账户无持仓
        position.set_succeed(true);
        msg_t pos = {msg_t::POS_STS, &position};
        ts->recv(pos);
        ts->wait_idle();

        auto order = make_order("rb1705", volume, price);
        msg_t msg = {msg_t::PLC_ORD, &order};
        ts->send(msg, strat);
        ts->wait_idle();

        REQUIRE(strat->results().size() == 1);
        return strat->results().back().reason();
    };

    SECTION("short_yesterday written as a positive number")
    {
        const char* risk = R"({
            "total_margin": 1000000, "default_max_size": 80, "default_max_net_size": 60,
            "max_size": { "rb": 30 }, "close_order": { "rb": 2 }, "margin": { "rb": 0.05 },
            "long_yesterday": { "rb1705": 0 }, "long_today": { "rb1705": 0 },
            "short_yesterday": { "rb1705": 2 }, "short_today": { "rb1705": 0 }
        })";
        REQUIRE(reject_reason(risk, 2, 3031.0) == order_result_t::EXCEED_MARGIN);
        REQUIRE(reject_reason(risk, -2, 3032.0) == order_result_t::EXCEED_MARGIN);
    }

    SECTION("positions left to CTP")
    {
        const char* risk = R"({
            "total_margin": 1000000, "default_max_size": 80, "default_max_net_size": 60,
            "max_size": { "rb": 30 }, "close_order": { "rb": 2 }, "margin": { "rb": 0.05 }
        })";
        REQUIRE(reject_reason(risk, 2, 3031.0) == order_result_t::NO_ERROR);
        REQUIRE(reject_reason(risk, -2, 3032.0) == order_result_t::NO_ERROR);
    }
}

namespace
{
    // 等日志落到文件里：logger 由后台线程写，先要求刷盘，再最多等 2 秒
    bool log_contains(const string& path, const string& needle)
    {
        log::logger_t::print("", log::logger_t::level_t::NONE);
        const auto deadline = chrono::steady_clock::now() + chrono::seconds(2);
        while (chrono::steady_clock::now() < deadline)
        {
            ifstream in(path);
            stringstream content;
            content << in.rdbuf();
            if (content.str().find(needle) != string::npos) return true;
            this_thread::sleep_for(chrono::milliseconds(5));
        }
        return false;
    }
}

// 保证金日志里的数字要能直接复算：10 手 × 100 × 0.14 × 乘数 19 = 2660
TEST_CASE("trade_server logs margin reserve, fill, release, reject and capital snapshot", "[trade][trade_server][margin]")
{
    const string path = "trade_server_margin_log_test.log";
    std::remove(path.c_str());
    log::logger_t::reset(path, log::logger_t::level_t::INFO);

    config_t::init_conf();
    config_t::_load_conf("risk", R"({
        "total_margin": 2800, "default_max_net_size": 100, "default_max_size": 100,
        "close_order": { "rb": 10 }, "margin": { "rb": 0.14 }
    })");
    auto td = make_shared<recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto strat = make_shared<strategy_collector_t>();

    auto open_order = make_order("rb1705", 10, 100.0);
    msg_t open_msg = {msg_t::PLC_ORD, &open_order};
    ts->send(open_msg, strat);
    ts->wait_idle();
    auto open_fill = make_fill(td->last_td_local_id(), "rb1705", 10, 100.0, place_order_t::OPEN);
    td->report(open_fill);
    ts->wait_idle();

    auto rejected = make_order("rb1705", 1, 100.0);
    msg_t rejected_msg = {msg_t::PLC_ORD, &rejected};
    ts->send(rejected_msg, strat);
    ts->wait_idle();
    REQUIRE(strat->results().back().reason() == order_result_t::EXCEED_MARGIN);

    auto close_order = make_order("rb1705", -5, 100.0);
    close_order.set_direction(place_order_t::CLOSE);
    msg_t close_msg = {msg_t::PLC_ORD, &close_order};
    ts->send(close_msg, strat);
    ts->wait_idle();
    auto close_fill = make_fill(td->last_td_local_id(), "rb1705", -5, 100.0, place_order_t::CLOSE_TODAY);
    td->report(close_fill);
    ts->wait_idle();

    query_customercapital_t capital;
    capital.set_succeed(true);
    auto* info = capital.add_info();
    info->set_availablecapital(100.0);
    info->set_currmargin(1330.0);
    info->set_commission(12.128);
    ts->recv(msg_t{msg_t::CUSCAP_STS, &capital});
    ts->wait_idle();

    CHECK(log_contains(path, "[order_ledger][margin] budget source=risk.conf total_margin=2800.00"));
    CHECK(log_contains(path, "[order_ledger][margin] rate contract=rb1705 rate=0.14 multiplier=19"));
    CHECK(log_contains(path, "contract=rb1705 volume=10 price=100 rate=0.14 multiplier=19 order_margin=2660.00 "
        "contract_margin=0.00->2660.00 total_margin=0.00->2660.00 budget=2800.00"));
    CHECK(log_contains(path, "direction=OPEN filled=10 canceled=0 order_price=100 fill_price=100 "
        "long_margin=0.00->2660.00 short_margin=0.00->0.00 contract_margin=2660.00->2660.00"));
    CHECK(log_contains(path, "[trade_server] order rejected reason=EXCEED_MARGIN contract=rb1705 volume=1 price=100 "
        "direction=OPEN legs=none margin_estimate=2926.00 margin_budget=2800.00 total_margin_cost=2660.00"));
    CHECK(log_contains(path, "direction=CLOSE_TODAY filled=-5 canceled=0 order_price=100 fill_price=100 "
        "long_margin=2660.00->1330.00 short_margin=0.00->0.00 contract_margin=2660.00->1330.00 total_margin=2660.00->1330.00"));
    CHECK(log_contains(path, "[order_ledger][margin] capital snapshot available=100.00 ctp_curr_margin=1330.00 "
        "ctp_frozen_margin=0.00 ctp_commission=12.13 ctp_frozen_commission=0.00 ledger_margin=1330.00 budget=2800.00 "
        "budget_source=risk.conf"));
    CHECK(log_contains(path, "[order_ledger][margin] risk.conf total_margin=2800.00 exceeds ctp_available_plus_margin=1430.00"));

    log::logger_t::reset("", log::logger_t::level_t::INFO);
    std::remove(path.c_str());
}

// 重载 risk.conf：每个合约生效的限额都打出来；从文件里删掉的按品种配置回到默认值，打 WARN
TEST_CASE("ledger logs effective limits and warns when a risk.conf entry is removed on reload", "[trade][ledger]")
{
    const string path = "ledger_limit_log_test.log";
    std::remove(path.c_str());
    log::logger_t::reset(path, log::logger_t::level_t::INFO);

    config_t::init_conf();
    config_t::_load_conf("symbol", R"({
        "rb": {"contract": "rb1705", "multiplier": 10},
        "hc": {"contract": "hc1705", "multiplier": 10}
    })");
    config_t::_load_conf("risk", R"({
        "default_max_size": 60, "default_max_net_size": 50,
        "max_size": {"rb": 30, "hc": 20}, "close_order": {"rb": 2}
    })");
    order_ledger_t ledger(true, risk_config_t::from_conf());
    CHECK(ledger.view("hc1705").max_size == 20);
    CHECK(log_contains(path, "[order_ledger][limit] defaults default_max_size=60 default_max_net_size=50 default_close_order=0"));
    CHECK(log_contains(path,
        "[order_ledger][limit] effective contract=rb1705 max_size=30 max_net_size=50 close_order=2 from_default=max_net_size"));
    CHECK(log_contains(path,
        "[order_ledger][limit] effective contract=hc1705 max_size=20 max_net_size=50 close_order=0 from_default=max_net_size,close_order"));

    config_t::_load_conf("risk", R"({
        "default_max_size": 60, "default_max_net_size": 50,
        "max_size": {"rb": 40}, "close_order": {"rb": 2}
    })");
    ledger.reload_config(risk_config_t::from_conf());
    CHECK(ledger.view("rb1705").max_size == 40);
    CHECK(ledger.view("hc1705").max_size == 60);
    CHECK(log_contains(path, "[order_ledger][limit] changed contract=rb1705 field=max_size from=30 to=40"));
    CHECK(log_contains(path,
        "[order_ledger][limit] conf entry removed, default applies contract=hc1705 field=max_size from=20 to=60"));
    CHECK(log_contains(path, "[order_ledger][limit] effective contract=hc1705 max_size=60 max_net_size=50 close_order=0 "
        "from_default=max_size,max_net_size,close_order"));

    log::logger_t::reset("", log::logger_t::level_t::INFO);
    std::remove(path.c_str());
}

// 一个进程跑多个账户：Ts、账本的日志标签和告警来源带上账户名；同一合约同一原因的拒单 10 秒内只打一条日志
TEST_CASE("trade_server tags logs with the account name and throttles repeated rejects", "[trade][trade_server][log]")
{
    const string path = "trade_server_account_tag_log_test.log";
    std::remove(path.c_str());
    log::logger_t::reset(path, log::logger_t::level_t::INFO);

    config_t::init_conf();
    config_t::_load_conf("risk", R"({"total_margin": 100, "default_max_size": 100, "default_max_net_size": 100,
        "margin": {"rb": 0.14}})");
    auto td = make_shared<recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td, true, "acct_x");
    auto strat = make_shared<strategy_collector_t>();
    CHECK(ts->account_state().source == "ts:acct_x");

    // 预算 100 不够开 1 手（100 × 0.14 × 乘数 19 = 266）：策略连发 3 笔同样的单
    for (int i = 0; i < 3; ++i)
    {
        auto order = make_order("rb1705", 1, 100.0);
        msg_t msg = {msg_t::PLC_ORD, &order};
        ts->send(msg, strat);
    }
    ts->wait_idle();
    // 拒单回报照常每笔都给策略，只是日志限频
    REQUIRE(strat->results().size() == 3u);
    for (const auto& result : strat->results()) CHECK(result.reason() == order_result_t::EXCEED_MARGIN);

    // 日志由后台线程写：打一行标记，等它落盘，之前的日志也都在文件里了
    PLOUTUS_LOGI("[test] account tag marker");
    REQUIRE(log_contains(path, "[test] account tag marker"));
    ifstream in(path);
    stringstream buffer;
    buffer << in.rdbuf();
    const string content = buffer.str();

    const string reject_line = "[trade_server:acct_x] order rejected reason=EXCEED_MARGIN contract=rb1705";
    size_t rejects = 0;
    for (auto at = content.find(reject_line); at != string::npos; at = content.find(reject_line, at + 1)) ++rejects;
    CHECK(rejects == 1u);
    CHECK(content.find("suppressed=0") != string::npos);
    CHECK(content.find("[trade_server] order rejected") == string::npos);
    CHECK(content.find("[order_ledger:acct_x][limit] defaults") != string::npos);
    CHECK(content.find("[order_ledger:acct_x][margin] budget source=risk.conf total_margin=100.00") != string::npos);

    log::logger_t::reset("", log::logger_t::level_t::INFO);
    std::remove(path.c_str());
}

namespace
{
    void report_capital(const shared_ptr<trade_server_t>& ts, double available, double curr_margin, double commission)
    {
        query_customercapital_t capital;
        capital.set_succeed(true);
        auto* info = capital.add_info();
        info->set_availablecapital(available);
        info->set_currmargin(curr_margin);
        info->set_commission(commission);
        ts->recv(msg_t{msg_t::CUSCAP_STS, &capital});
        ts->wait_idle();
    }

    // 只读一次：先刷盘再稍等，用来确认某行没有出现
    string log_text(const string& path)
    {
        log::logger_t::print("", log::logger_t::level_t::NONE);
        this_thread::sleep_for(chrono::milliseconds(200));
        ifstream in(path);
        stringstream content;
        content << in.rdbuf();
        return content.str();
    }
}

// 启动资金查询应答之后按 capital_check_seconds 定时再查
TEST_CASE("trade_server queries capital again every capital_check_seconds", "[trade][trade_server][capital_check]")
{
    config_t::init_conf();
    config_t::_load_conf("risk", R"({"total_margin": 2800, "default_max_size": 100, "default_max_net_size": 100,
        "margin": {"rb": 0.14}, "capital_check_seconds": 1})");
    auto td = make_shared<recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    REQUIRE(td->capital_queries() == 0);

    report_capital(ts, 10000.0, 0.0, 0.0);   // 启动资金快照
    const auto deadline = chrono::steady_clock::now() + chrono::seconds(4);
    while (td->capital_queries() < 2 && chrono::steady_clock::now() < deadline)
    {
        this_thread::sleep_for(chrono::milliseconds(20));
    }
    REQUIRE(td->capital_queries() >= 2);

    // 改成 0 后不再查
    config_t::_load_conf("risk", R"({"total_margin": 2800, "default_max_size": 100, "default_max_net_size": 100,
        "margin": {"rb": 0.14}, "capital_check_seconds": 0})");
    ts->reload_config();
    ts->wait_idle();
    const int queries = td->capital_queries();
    this_thread::sleep_for(chrono::milliseconds(1500));
    REQUIRE(td->capital_queries() == queries);
}

// 账本占用 2660（10 手 × 100 × 0.14 × 19），预算 2800：余量 140
TEST_CASE("trade_server reconciles ledger margin and headroom with CTP capital", "[trade][trade_server][capital_check]")
{
    const string path = "trade_server_capital_check_test.log";
    std::remove(path.c_str());
    log::logger_t::reset(path, log::logger_t::level_t::INFO);

    config_t::init_conf();
    config_t::_load_conf("risk", R"({"total_margin": 2800, "default_max_size": 100, "default_max_net_size": 100,
        "margin": {"rb": 0.14}, "capital_check_tolerance": 0.01})");
    auto td = make_shared<recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto strat = make_shared<strategy_collector_t>();
    report_capital(ts, 10000.0, 0.0, 0.0);   // 启动资金快照：预算来自 risk.conf，不变

    auto open_order = make_order("rb1705", 10, 100.0);
    msg_t open_msg = {msg_t::PLC_ORD, &open_order};
    ts->send(open_msg, strat);
    ts->wait_idle();
    auto open_fill = make_fill(td->last_td_local_id(), "rb1705", 10, 100.0, place_order_t::OPEN);
    td->report(open_fill);
    ts->wait_idle();

    report_capital(ts, 140.0, 2660.0, 5.0);
    report_capital(ts, 140.0, 2660.0, 7.5);
    CHECK(log_contains(path, "[order_ledger][capital_check] config interval_seconds=0 tolerance=0.01"));
    CHECK(log_contains(path, "[order_ledger][capital_check] available=140.00 ctp_margin=2660.00 ctp_curr_margin=2660.00 "
        "ctp_frozen_margin=0.00 ledger_margin=2660.00 margin_diff=0.00 budget=2800.00 ledger_headroom=140.00 "
        "ctp_commission=5.00 ctp_commission_delta=nan"));
    CHECK(log_contains(path, "ctp_commission=7.50 ctp_commission_delta=2.50"));

    // 柜台占用少了 660：第一次只记数，连续第二次才 WARN
    report_capital(ts, 140.0, 2000.0, 7.5);
    CHECK(log_text(path).find("ledger margin differs from ctp") == string::npos);
    report_capital(ts, 140.0, 2000.0, 7.5);
    CHECK(log_contains(path, "[order_ledger][capital_check] ledger margin differs from ctp ledger_margin=2660.00 "
        "ctp_margin=2000.00 diff=660.00 tolerance=26.60 checks=2"));

    // 柜台可用只剩 50，账本还以为能再开 140 的仓
    report_capital(ts, 50.0, 2660.0, 7.5);
    report_capital(ts, 50.0, 2660.0, 7.5);
    CHECK(log_contains(path, "[order_ledger][capital_check] ledger headroom exceeds ctp available ledger_headroom=140.00 "
        "available=50.00 tolerance=28.00 checks=2"));

    log::logger_t::reset("", log::logger_t::level_t::INFO);
    std::remove(path.c_str());
}

TEST_CASE("trade_server shutdown drains queued orders then drops new ones", "[trade][trade_server][shutdown]")
{
    config_t::init_conf();
    auto td = make_shared<recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto strat = make_shared<strategy_collector_t>();

    // 关停前 wait_idle：单和回报都处理完
    for (int i = 0; i < 3; ++i)
    {
        REQUIRE(ts->submit_order(make_order("rb1705", 1, 100.0 + i), strat) != 0);
    }
    ts->wait_idle();
    REQUIRE(strat->results().size() == 3);

    // 不等就关停：已排队的单照样发到柜台，关停期间到达的回报不再处理。
    // 柜台先卡住这两笔单，等 shutdown 置了停止标志（wait_idle 这时才返回）再放行，
    // 不依赖工作线程比测试线程慢
    promise<void> release;
    const shared_future<void> released = release.get_future().share();
    td->before_place = [released] { released.wait(); };
    for (int i = 0; i < 2; ++i)
    {
        REQUIRE(ts->submit_order(make_order("rb1705", 1, 110.0 + i), strat) != 0);
    }
    thread releaser([&ts, &release]
    {
        ts->wait_idle();
        release.set_value();
    });
    ts->shutdown();
    releaser.join();
    REQUIRE(td->last_td_local_id() == 1005);
    REQUIRE(strat->results().size() == 3);

    // 关停后的新单丢弃，不到柜台、不回策略
    REQUIRE(ts->submit_order(make_order("rb1705", 1, 100.0), strat) == 0);
    auto order = make_order("rb1705", 1, 100.0);
    msg_t msg = {msg_t::PLC_ORD, &order};
    ts->send(msg, strat);
    ts->wait_idle();
    REQUIRE(td->last_td_local_id() == 1005);
    REQUIRE(strat->results().size() == 3);

    REQUIRE_NOTHROW(ts->shutdown());
}

TEST_CASE("trade_server shutdown refuses to run on its own worker thread", "[trade][trade_server][shutdown]")
{
    config_t::init_conf();
    auto td = make_shared<recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto strat = make_shared<strategy_collector_t>();
    trade_server_t* raw = ts.get();
    atomic<bool> threw{ false };
    strat->on_result = [raw, &threw](const order_result_t&)
    {
        try
        {
            raw->shutdown();
        }
        catch (const std::logic_error&)
        {
            threw = true;
        }
    };

    REQUIRE(ts->submit_order(make_order("rb1705", 1, 100.0), strat) != 0);
    ts->wait_idle();
    REQUIRE(threw);

    // 没被停掉，照常下单
    strat->on_result = nullptr;
    REQUIRE(ts->submit_order(make_order("rb1705", 1, 101.0), strat) != 0);
    ts->wait_idle();
    REQUIRE(td->last_td_local_id() == 1002);
    ts->shutdown();
}

namespace
{
    // 收下 Ts 报的告警（只留指定来源的）
    class source_alert_sink_t final : public monitor::alert_sink_i
    {
        public:
            explicit source_alert_sink_t(string source) : source_(std::move(source)) {}

            void on_alert(const monitor::alert_t& alert) override
            {
                if (alert.source != source_) return;

                lock_guard<mutex> guard(lock_);
                alerts_.push_back(alert);
            }

            vector<monitor::alert_t> alerts() const
            {
                lock_guard<mutex> guard(lock_);
                return alerts_;
            }

        private:
            string source_;
            mutable mutex lock_;
            vector<monitor::alert_t> alerts_;
    };

    void report_position(const shared_ptr<trade_server_t>& ts, int64_t long_today, int64_t short_today)
    {
        query_position_t position;
        position.set_succeed(true);
        if (long_today != 0)
        {
            auto* info = position.add_info();
            info->set_contract("rb1705");
            info->set_todayposition(long_today);
            info->set_ydposition(0);
        }

        if (short_today != 0)
        {
            auto* info = position.add_info();
            info->set_contract("rb1705");
            info->set_todayposition(short_today);
            info->set_ydposition(0);
        }
        ts->recv(msg_t{msg_t::POS_STS, &position});
        ts->wait_idle();
    }

    // 告警中心是进程单例：登记一个只收本测试来源的出口，测试结束时去掉
    struct alert_capture_t
    {
        explicit alert_capture_t(const string& source) : sink(make_shared<source_alert_sink_t>(source))
        {
            monitor::alert_center_t::instance().reset();
            monitor::alert_center_t::instance().add_sink(sink);
        }

        ~alert_capture_t() { monitor::alert_center_t::instance().remove_sink(sink); }

        size_t count(const string& code) const
        {
            size_t n = 0;
            for (const auto& alert : sink->alerts())
            {
                if (alert.code == code) ++n;
            }
            return n;
        }

        shared_ptr<source_alert_sink_t> sink;
    };
}

// 启动持仓快照之后的持仓应答按盘中对账处理：连续两次对不上报一次 critical，对上后报 cleared
TEST_CASE("trade_server alerts on consecutive position mismatches and reports account state", "[trade][trade_server][position_check]")
{
    config_t::init_conf();
    config_t::_load_conf("risk", R"({"total_margin": 2800, "default_max_size": 100, "default_max_net_size": 100,
        "margin": {"rb": 0.14}})");
    alert_capture_t capture("ts:position_check_test");
    auto td = make_shared<recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    ts->set_alert_source("ts:position_check_test");

    auto state = ts->account_state();
    CHECK(state.source == "ts:position_check_test");
    CHECK_FALSE(state.position_snapshot_ready);
    CHECK_FALSE(state.position_mismatch);

    report_position(ts, 3, -1);   // 启动快照
    state = ts->account_state();
    CHECK(state.position_snapshot_ready);
    REQUIRE(state.ledger.contracts.size() == 1u);
    CHECK(state.ledger.contracts[0].contract == "rb1705");
    CHECK(state.ledger.contracts[0].position.bought == 3);
    CHECK(state.ledger.contracts[0].position.shorten == -1);
    CHECK(state.ledger.contracts[0].margin_rate == Approx(0.14));
    CHECK(state.ledger.margin_budget == Approx(2800.0));
    CHECK(state.ledger.budget_from_conf);
    CHECK(state.live_orders == 0u);

    report_position(ts, 3, -1);   // 一致
    report_position(ts, 2, -1);   // 第一次对不上：不报
    CHECK(capture.count("position_mismatch") == 0u);
    CHECK_FALSE(ts->account_state().position_mismatch);

    report_position(ts, 2, -1);   // 连续第二次：报
    REQUIRE(capture.count("position_mismatch") == 1u);
    const auto alerts = capture.sink->alerts();
    CHECK(alerts.back().severity == monitor::severity_t::critical);
    CHECK(alerts.back().message.find("rb1705 ledger_long=3 ledger_short=-1 counter_long=2 counter_short=-1") != string::npos);
    CHECK(ts->account_state().position_mismatch);

    report_position(ts, 2, -1);   // 还在告警中：不重复报
    CHECK(capture.count("position_mismatch") == 1u);

    report_position(ts, 3, -1);   // 对上了
    CHECK(capture.count("position_mismatch_cleared") == 1u);
    CHECK_FALSE(ts->account_state().position_mismatch);

    // 账本本身不被盘中查询改掉
    CHECK(ts->account_state().ledger.contracts[0].position.bought == 3);
}

TEST_CASE("trade_server queries position every position_check_seconds after the snapshot", "[trade][trade_server][position_check]")
{
    config_t::init_conf();
    config_t::_load_conf("risk", R"({"total_margin": 2800, "default_max_size": 100, "default_max_net_size": 100,
        "margin": {"rb": 0.14}, "position_check_seconds": 1})");
    auto td = make_shared<recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    // 启动快照之前不查
    this_thread::sleep_for(chrono::milliseconds(300));
    REQUIRE(td->position_queries() == 0);

    report_position(ts, 1, 0);
    // 第一次多等半个间隔（1.5 秒），之后每秒一次
    const auto deadline = chrono::steady_clock::now() + chrono::seconds(5);
    while (td->position_queries() < 2 && chrono::steady_clock::now() < deadline)
    {
        this_thread::sleep_for(chrono::milliseconds(20));
    }
    REQUIRE(td->position_queries() >= 2);

    // 改成 0 后不再查
    config_t::_load_conf("risk", R"({"total_margin": 2800, "default_max_size": 100, "default_max_net_size": 100,
        "margin": {"rb": 0.14}, "position_check_seconds": 0})");
    ts->reload_config();
    ts->wait_idle();
    const int queries = td->position_queries();
    this_thread::sleep_for(chrono::milliseconds(1500));
    REQUIRE(td->position_queries() == queries);
}

// 资金对账的两项各自在连续两次超差时报 warning，恢复后报 cleared
TEST_CASE("trade_server raises margin and headroom alerts from capital checks", "[trade][trade_server][capital_check]")
{
    config_t::init_conf();
    config_t::_load_conf("risk", R"({"total_margin": 2800, "default_max_size": 100, "default_max_net_size": 100,
        "margin": {"rb": 0.14}, "capital_check_tolerance": 0.01})");
    alert_capture_t capture("ts:capital_check_test");
    auto td = make_shared<recording_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    ts->set_alert_source("ts:capital_check_test");
    report_capital(ts, 10000.0, 0.0, 0.0);   // 启动资金快照

    // 账本没占用，柜台占用 500：保证金对不上；可用 100 < 余量 2800：余量不足
    report_capital(ts, 100.0, 500.0, 0.0);
    CHECK(capture.count("margin_mismatch") == 0u);
    report_capital(ts, 100.0, 500.0, 0.0);
    CHECK(capture.count("margin_mismatch") == 1u);
    CHECK(capture.count("headroom_shortfall") == 1u);
    auto state = ts->account_state();
    CHECK(state.capital_snapshot_ready);
    CHECK(state.margin_mismatch);
    CHECK(state.headroom_shortfall);

    report_capital(ts, 100.0, 500.0, 0.0);   // 告警中不重复报
    CHECK(capture.count("margin_mismatch") == 1u);

    report_capital(ts, 10000.0, 0.0, 0.0);
    CHECK(capture.count("margin_mismatch_cleared") == 1u);
    CHECK(capture.count("headroom_shortfall_cleared") == 1u);
    state = ts->account_state();
    CHECK_FALSE(state.margin_mismatch);
    CHECK_FALSE(state.headroom_shortfall);
}
