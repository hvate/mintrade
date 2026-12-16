/*
 * 柜台连接状态（TD_SESSION）：Ts 断线期间拒新单、转发状态给策略、重新登录后核对挂单和资金；
 * 订单流水按登录给的交易日命名，换交易日时换文件。
 */

#include "config_fake.h"
#include "scripted_td.h"

#include <ploutus/trade/risk/risk_config_t.h>
#include <ploutus/trade/server/trade_server_t.h>

#include <chrono>
#include <cstdio>
#include <fstream>
#include <memory>
#include <string>
#include <thread>
#include <vector>
#include <unistd.h>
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

    // 流水里某种事件的行数；文件不存在时为 -1
    int journal_lines(const string& path, const string& event)
    {
        ifstream in(path);
        if (!in) return -1;

        int count = 0;
        string line;
        while (getline(in, line))
        {
            if (line.compare(0, event.size() + 1, event + " ") == 0) ++count;
        }
        return count;
    }

    string daily_path(const string& account, const string& day)
    {
        return "./orders_" + account + "_" + day + ".log";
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

TEST_CASE("trade_server waits for the Td login and names the order journal by its trading day", "[trade][td_session][journal]")
{
    config_t::init_conf();
    const string account = "td_session_daily_" + to_string(::getpid());
    const auto path = daily_path(account, "20261215");
    std::remove(path.c_str());

    auto td = make_shared<session_td_t>();
    td->push(td_session_t::CONNECTED);
    auto ts = new_ts(td);
    CHECK(ts->td_trading_day().empty());

    // 夜盘登录：柜台给的是下一个交易日
    thread login([td]
    {
        this_thread::sleep_for(chrono::milliseconds(50));
        td->log_in("20261215");
    });
    const auto opened = ts->open_daily_journal(".", account, chrono::seconds(5));
    login.join();
    CHECK(opened == path);
    CHECK(ts->td_trading_day() == "20261215");

    auto strategy = make_shared<collector_t>();
    ts->submit_order(make_order("rb1705", 1, 3500.0), strategy);
    ts->wait_idle();
    CHECK(journal_lines(path, "place") == 1);
    std::remove(path.c_str());
}

TEST_CASE("trade_server opens no daily journal when the Td gives no trading day in time", "[trade][td_session][journal]")
{
    config_t::init_conf();
    const string account = "td_session_no_login_" + to_string(::getpid());

    // 一直没登录上
    auto td = make_shared<session_td_t>();
    td->push(td_session_t::CONNECTED);
    auto ts = new_ts(td);
    CHECK(ts->open_daily_journal(".", account, chrono::milliseconds(50)).empty());

    // 登录了但柜台不给交易日（Td 不推交易日的柜台同样如此）
    td->push(td_session_t::LOGGED_IN);
    CHECK(ts->open_daily_journal(".", account, chrono::milliseconds(50)).empty());
    CHECK(ts->td_trading_day().empty());
}

TEST_CASE("trade_server moves to a new order journal and order counts when the Td logs in on a new trading day", "[trade][td_session][journal]")
{
    config_t::init_conf();
    const string account = "td_session_roll_" + to_string(::getpid());
    const auto first_day = daily_path(account, "20261214");
    const auto next_day = daily_path(account, "20261215");
    std::remove(first_day.c_str());
    std::remove(next_day.c_str());

    auto td = make_shared<session_td_t>();
    td->log_in("20261214");
    auto ts = trade_server_t::new_trade_server_with_config(td, []
    {
        auto config = roomy();
        config.max_orders["rb1705"] = 2;
        return config;
    });
    REQUIRE(ts->open_daily_journal(".", account, chrono::seconds(5)) == first_day);

    auto strategy = make_shared<collector_t>();
    ts->submit_order(make_order("rb1705", 1, 3500.0), strategy);
    ts->submit_order(make_order("rb1705", 1, 3500.0), strategy);
    ts->wait_idle();
    td->report(0, order_result_t::FILLED, 1, 0, 3500.0, 3500.0);
    td->report(1, order_result_t::ACCEPT, 0, 0);
    ts->wait_idle();
    ts->submit_order(make_order("rb1705", 1, 3500.0), strategy);
    ts->wait_idle();
    CHECK(last_reason(*strategy) == order_result_t::EXCEED_ORDER_LIMIT);

    // 同一交易日断线重连不换文件
    td->push(td_session_t::DISCONNECTED);
    td->log_in("20261214");
    ts->wait_idle();
    CHECK(journal_lines(next_day, "place") == -1);
    CHECK(ts->account_status().counters.at("rb1705").orders == 2);

    // 收盘后柜台换交易日，重新登录：笔数从新交易日算起，流水写进新文件
    td->push(td_session_t::DISCONNECTED);
    td->log_in("20261215");
    ts->wait_idle();
    CHECK(ts->td_trading_day() == "20261215");
    CHECK(ts->account_status().counters.count("rb1705") == 0);

    ts->submit_order(make_order("rb1705", 1, 3500.0), strategy);
    ts->wait_idle();
    REQUIRE(td->submissions.size() == 3);
    CHECK(journal_lines(first_day, "place") == 2);
    CHECK(journal_lines(next_day, "place") == 1);
    CHECK(ts->account_status().counters.at("rb1705").orders == 1);

    // 前一交易日的单晚到的回报记进新文件，不算新交易日的笔数
    td->report(1, order_result_t::CANCEL, 0, 1);
    ts->wait_idle();
    CHECK(journal_lines(next_day, "report") == 1);
    ts.reset();

    // 新交易日重启：只按新文件续编、计数
    auto restarted_td = make_shared<session_td_t>();
    restarted_td->log_in("20261215");
    auto restarted = new_ts(restarted_td);
    REQUIRE(restarted->open_daily_journal(".", account, chrono::seconds(5)) == next_day);
    CHECK(restarted->account_status().counters.at("rb1705").orders == 1);
    std::remove(first_day.c_str());
    std::remove(next_day.c_str());
}
