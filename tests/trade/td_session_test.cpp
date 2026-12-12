/*
 * 柜台连接状态（TD_SESSION）：Ts 断线期间拒新单、转发状态给策略、重新登录后核对挂单和资金。
 */

#include "config_fake.h"
#include "scripted_td.h"

#include <ploutus/trade/risk_config_t.h>
#include <ploutus/trade/trade_server_t.h>

#include <memory>
#include <string>
#include <vector>
#include <catch.hpp>

using namespace std;
using namespace ploutus::trade;
using namespace ploutus::protobuf;

using fake::config_t;
using ts_test::collector_t;
using ts_test::make_order;
using ts_test::session_td_t;

namespace
{
    risk_config_t roomy()
    {
        risk_config_t config;
        config.total_margin = 10000000;
        config.default_max_size = 100;
        config.default_max_net_size = 100;
        config.margin_rate["rb1705"] = 0.14;
        return config;
    }

    shared_ptr<trade_server_t> new_ts(const shared_ptr<session_td_t>& td)
    {
        return trade_server_t::new_trade_server_with_config(td, [] { return roomy(); });
    }

    order_result_t::reject_reason_t last_reason(const collector_t& strategy)
    {
        REQUIRE_FALSE(strategy.results.empty());
        return strategy.results.back().reason();
    }
} // namespace

TEST_CASE("trade_server rejects new orders while the Td is not logged in and tells strategies", "[trade][td_session]")
{
    config_t::init_conf();
    auto td = make_shared<session_td_t>();
    auto ts = new_ts(td);
    auto strategy = make_shared<collector_t>();
    CHECK(ts->td_session_state() == td_session_t::LOGGED_IN);   // 还没推过状态：按已登录处理

    const auto live = ts->submit_order(make_order("rb1705", 1, 3500.0), strategy);
    ts->wait_idle();
    td->report(0, order_result_t::ACCEPT, 0, 0);
    ts->wait_idle();

    td->push(td_session_t::DISCONNECTED);
    ts->wait_idle();
    CHECK(ts->td_session_state() == td_session_t::DISCONNECTED);
    REQUIRE(strategy->sessions.size() == 1);
    CHECK(strategy->sessions.back() == td_session_t::DISCONNECTED);

    ts->submit_order(make_order("rb1705", 1, 3500.0), strategy);
    ts->wait_idle();
    CHECK(last_reason(*strategy) == order_result_t::TD_DISCONNECTED);
    CHECK(td->submissions.size() == 1);

    // 撤单照常发给柜台
    cancel_order_t cancel;
    cancel.set_local_id(live);
    msg_t request{ msg_t::ABT_ORD, &cancel };
    ts->send(request, strategy);
    ts->wait_idle();
    CHECK(td->cancels.size() == 1);

    td->push(td_session_t::DISCONNECTED);   // 同一状态不重复转发
    td->push(td_session_t::CONNECTED);
    ts->wait_idle();
    CHECK(strategy->sessions.size() == 2);
    ts->submit_order(make_order("rb1705", 1, 3500.0), strategy);
    ts->wait_idle();
    CHECK(last_reason(*strategy) == order_result_t::TD_DISCONNECTED);

    td->push(td_session_t::LOGGED_IN);
    ts->wait_idle();
    CHECK(strategy->sessions.back() == td_session_t::LOGGED_IN);
    ts->submit_order(make_order("rb1705", 1, 3500.0), strategy);
    ts->wait_idle();
    CHECK(td->submissions.size() == 2);
}

TEST_CASE("trade_server queries live orders and capital again after the Td logs in again", "[trade][td_session]")
{
    config_t::init_conf();
    auto td = make_shared<session_td_t>();
    auto ts = new_ts(td);
    auto strategy = make_shared<collector_t>();

    // 启动资金查询有了应答，之后重连要再查一次
    query_customercapital_t capital;
    capital.set_succeed(true);
    capital.add_info()->set_availablecapital(1000000.0);
    msg_t capital_msg{ msg_t::CUSCAP_STS, &capital };
    ts->recv(capital_msg);

    const auto acked = ts->submit_order(make_order("rb1705", 1, 3500.0), strategy);
    const auto unacked = ts->submit_order(make_order("rb1705", 1, 3490.0), strategy);
    ts->wait_idle();
    td->report(0, order_result_t::ACCEPT, 0, 0);
    ts->wait_idle();
    REQUIRE(ts->pending_requests().empty());

    const auto queries_before = td->queries;
    td->push(td_session_t::DISCONNECTED);
    td->push(td_session_t::LOGGED_IN);
    ts->wait_idle();

    // pending_requests 在工作线程上执行，排在已到期的核对定时任务之后
    const auto pending = ts->pending_requests();
    CHECK(pending.size() == 2);
    CHECK(pending.count(acked) == 1);
    CHECK(pending.count(unacked) == 1);
    REQUIRE(td->reconciled.size() == 1);                    // 3 秒查一笔，先查单号小的
    CHECK(td->reconciled[0] == td->submissions[0].td_id);
    CHECK(td->queries == queries_before + 1);               // 资金再查一次

    // 柜台对查询的应答就是普通回报：到了就离开待核对表
    td->report(0, order_result_t::FILLED, 1, 0, 3500.0, 3500.0);
    ts->wait_idle();
    const auto remaining = ts->pending_requests();
    CHECK(remaining.count(acked) == 0);
    CHECK(remaining.count(unacked) == 1);
}

TEST_CASE("a Td still logging in when the trade server starts holds orders until login", "[trade][td_session]")
{
    config_t::init_conf();
    auto td = make_shared<session_td_t>();
    td->push(td_session_t::CONNECTED);   // Ts 登记时立即收到当前状态
    auto ts = new_ts(td);
    auto strategy = make_shared<collector_t>();

    ts->submit_order(make_order("rb1705", 1, 3500.0), strategy);
    ts->wait_idle();
    CHECK(last_reason(*strategy) == order_result_t::TD_DISCONNECTED);
    CHECK(td->submissions.empty());

    td->push(td_session_t::LOGGED_IN);
    ts->submit_order(make_order("rb1705", 1, 3500.0), strategy);
    ts->wait_idle();
    CHECK(td->submissions.size() == 1);
    CHECK(strategy->sessions.back() == td_session_t::LOGGED_IN);   // 被拒过的策略也登记了
}
