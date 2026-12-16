/*
 * account_guard_t：按合约的报单 / 撤单笔数、当日亏损熔断、停止交易，以及经过 Ts 的整条链路。
 */

#include "config_fake.h"
#include "scripted_td.h"

#include <ploutus/trade/risk/account_guard_t.h>
#include <ploutus/json/json.h>
#include <ploutus/trade/risk/risk_config_t.h>
#include <ploutus/trade/server/trade_server_t.h>

#include <cstdio>
#include <memory>
#include <string>
#include <unistd.h>
#include <catch.hpp>

using namespace std;
using namespace ploutus::trade;
using namespace ploutus::protobuf;

using fake::config_t;
using ts_test::collector_t;
using ts_test::make_order;
using ts_test::scripted_td_t;

namespace
{
    // 返回的文档是临时对象，活到所在完整表达式结束，够 risk_config_t::parse 用
    ploutus::json::document_t parse_json(const string& text)
    {
        ploutus::json::document_t doc;
        REQUIRE(doc.parse_string(text));
        return doc;
    }

    // 保证金预算足够；extra 拼进 risk.conf
    risk_config_t guarded(const string& extra)
    {
        return risk_config_t::parse(parse_json(R"({
            "total_margin": 10000000, "default_max_size": 100, "default_max_net_size": 100,
            "margin": { "rb": 0.14 })" + extra + "}").root(),
            parse_json(R"({ "rb": { "contract": "rb1705", "multiplier": 10 } })").root());
    }

    query_customercapital_t capital_with_pnl(const double close_profit, const double position_profit, const double commission)
    {
        query_customercapital_t capital;
        capital.set_succeed(true);
        auto* info = capital.add_info();
        info->set_availablecapital(1000000.0);
        info->set_close_profit(close_profit);
        info->set_position_profit(position_profit);
        info->set_commission(commission);
        return capital;
    }

    void cancel(const shared_ptr<trade_server_t>& ts, const uint64_t id, const shared_ptr<collector_t>& strategy)
    {
        cancel_order_t request;
        request.set_local_id(id);
        msg_t msg{ msg_t::ABT_ORD, &request };
        ts->send(msg, strategy);
        ts->wait_idle();
    }

    place_order_t close_order(const int64_t volume)
    {
        auto order = make_order("rb1705", volume, 3600.0);
        order.set_direction(place_order_t::CLOSE);
        return order;
    }

    order_result_t::reject_reason_t last_reason(const collector_t& strategy)
    {
        REQUIRE_FALSE(strategy.results.empty());
        return strategy.results.back().reason();
    }
} // namespace

TEST_CASE("account_guard_t limits orders and cancels per contract", "[trade][account_guard]")
{
    risk_config_t config;
    config.default_max_orders = 3;
    config.max_orders["rb1705"] = 2;
    config.max_cancels["cu1705"] = 1;
    account_guard_t guard(config);

    CHECK(guard.check("rb1705", true, 1) == order_result_t::NO_ERROR);
    CHECK(guard.check("rb1705", true, 3) == order_result_t::EXCEED_ORDER_LIMIT);   // 拆单的各段一起算
    guard.count_order("rb1705");
    guard.count_order("rb1705");
    CHECK(guard.check("rb1705", false, 1) == order_result_t::EXCEED_ORDER_LIMIT);  // 平仓单也计数
    CHECK(guard.check("hc1705", true, 3) == order_result_t::NO_ERROR);             // 没单独配置的走默认 3
    CHECK(guard.check("hc1705", true, 4) == order_result_t::EXCEED_ORDER_LIMIT);

    guard.count_cancel("hc1705");
    CHECK(guard.check("hc1705", true, 1) == order_result_t::NO_ERROR);             // 撤单默认不限
    guard.count_cancel("cu1705");
    CHECK(guard.check("cu1705", false, 1) == order_result_t::EXCEED_CANCEL_LIMIT);

    // 流水恢复取较大值，不会把已计的改小
    guard.restore({ { "rb1705", { 1, 0 } }, { "ag1706", { 5, 2 } } });
    CHECK(guard.counters("rb1705").orders == 2);
    CHECK(guard.counters("ag1706").orders == 5);
    CHECK(guard.counters("ag1706").cancels == 2);

    // 重载配置：计数保留，限额换新
    config.max_orders["rb1705"] = 10;
    guard.reload(config);
    CHECK(guard.check("rb1705", true, 1) == order_result_t::NO_ERROR);
    CHECK(guard.status().counters.at("rb1705").orders == 2);
}

TEST_CASE("account_guard_t trips the daily loss limit once and halts opening orders", "[trade][account_guard]")
{
    risk_config_t config;
    config.max_daily_loss = 1000.0;
    account_guard_t guard(config);

    // 柜台不报盈亏：不查亏损
    query_customercapital_t bare;
    bare.set_succeed(true);
    bare.add_info()->set_availablecapital(5000.0);
    CHECK_FALSE(guard.on_capital(bare));
    CHECK_FALSE(guard.daily_pnl().has_value());

    CHECK_FALSE(guard.on_capital(capital_with_pnl(-300.0, -500.0, 100.0)));
    REQUIRE(guard.daily_pnl().has_value());
    CHECK(*guard.daily_pnl() == Approx(-900.0));
    CHECK_FALSE(guard.halted());

    CHECK(guard.on_capital(capital_with_pnl(-500.0, -500.0, 100.0)));
    CHECK(guard.halted());
    CHECK(guard.halt_reason().find("daily loss") != string::npos);
    CHECK_FALSE(guard.on_capital(capital_with_pnl(-800.0, -500.0, 100.0)));   // 已停止，不算新触发

    CHECK(guard.check("rb1705", true, 1) == order_result_t::TRADING_HALTED);
    CHECK(guard.check("rb1705", false, 1) == order_result_t::NO_ERROR);         // 纯平仓放行

    CHECK(guard.resume());
    CHECK_FALSE(guard.halted());
    CHECK_FALSE(guard.resume());
    CHECK(guard.halt("operator"));
    CHECK_FALSE(guard.halt("again"));
    CHECK(guard.halt_reason() == "operator");

    // max_daily_loss 为 0 不查
    account_guard_t unlimited{ risk_config_t{} };
    CHECK_FALSE(unlimited.on_capital(capital_with_pnl(-1e9, 0.0, 0.0)));
    CHECK_FALSE(unlimited.halted());
}

TEST_CASE("trade_server rejects new orders once the order or cancel count of a contract is used up", "[trade][account_guard]")
{
    config_t::init_conf();
    SECTION("order count")
    {
        auto td = make_shared<scripted_td_t>();
        auto ts = trade_server_t::new_trade_server_with_config(td, [] { return guarded(R"(, "max_orders": { "rb": 2 })"); });
        auto strategy = make_shared<collector_t>();
        ts->submit_order(make_order("rb1705", 1, 3500.0), strategy);
        ts->submit_order(make_order("rb1705", 1, 3500.0), strategy);
        ts->submit_order(make_order("rb1705", 1, 3500.0), strategy);
        ts->wait_idle();
        CHECK(td->submissions.size() == 2);
        CHECK(last_reason(*strategy) == order_result_t::EXCEED_ORDER_LIMIT);
        CHECK(ts->account_status().counters.at("rb1705").orders == 2);
    }

    SECTION("cancel count blocks new orders but not cancels")
    {
        auto td = make_shared<scripted_td_t>();
        auto ts = trade_server_t::new_trade_server_with_config(td, [] { return guarded(R"(, "max_cancels": { "rb": 1 })"); });
        auto strategy = make_shared<collector_t>();
        const auto first = ts->submit_order(make_order("rb1705", 1, 3500.0), strategy);
        const auto second = ts->submit_order(make_order("rb1705", 1, 3500.0), strategy);
        ts->wait_idle();
        td->report(0, order_result_t::ACCEPT, 0, 0);
        td->report(1, order_result_t::ACCEPT, 0, 0);
        ts->wait_idle();

        cancel(ts, first, strategy);
        CHECK(td->cancels.size() == 1);
        ts->submit_order(make_order("rb1705", 1, 3500.0), strategy);
        ts->wait_idle();
        CHECK(last_reason(*strategy) == order_result_t::EXCEED_CANCEL_LIMIT);
        CHECK(td->submissions.size() == 2);

        cancel(ts, second, strategy);   // 撤单本身不拦
        CHECK(td->cancels.size() == 2);
        CHECK(ts->account_status().counters.at("rb1705").cancels == 2);
    }
}

TEST_CASE("halt_trading cancels live orders and accepts only close orders until resumed", "[trade][account_guard]")
{
    config_t::init_conf();
    auto td = make_shared<scripted_td_t>();
    auto ts = trade_server_t::new_trade_server_with_config(td, [] { return guarded(""); });
    auto strategy = make_shared<collector_t>();

    // 第 0 笔成交 1 手留作可平仓位；第 1 笔挂着；第 2 笔还没 ACCEPT，撤单要等它
    ts->submit_order(make_order("rb1705", 1, 3500.0), strategy);
    ts->submit_order(make_order("rb1705", 1, 3500.0), strategy);
    ts->submit_order(make_order("rb1705", 1, 3500.0), strategy);
    ts->wait_idle();
    td->report(0, order_result_t::FILLED, 1, 0, 3500.0, 3500.0);
    td->report(1, order_result_t::ACCEPT, 0, 0);
    ts->wait_idle();

    ts->halt_trading("operator stop");
    ts->wait_idle();
    REQUIRE(td->cancels.size() == 1);
    CHECK(td->cancels[0].local_id() == td->submissions[1].td_id);
    const auto status = ts->account_status();
    CHECK(status.halted);
    CHECK(status.halt_reason == "operator stop");

    td->report(2, order_result_t::ACCEPT, 0, 0);
    ts->wait_idle();
    REQUIRE(td->cancels.size() == 2);
    CHECK(td->cancels[1].local_id() == td->submissions[2].td_id);
    td->report(1, order_result_t::CANCEL, 0, 1);
    td->report(2, order_result_t::CANCEL, 0, 1);
    ts->wait_idle();

    ts->submit_order(make_order("rb1705", 1, 3500.0), strategy);
    ts->wait_idle();
    CHECK(last_reason(*strategy) == order_result_t::TRADING_HALTED);
    CHECK(td->submissions.size() == 3);

    ts->submit_order(close_order(-1), strategy);   // 平今仓放行
    ts->wait_idle();
    REQUIRE(td->submissions.size() == 4);
    CHECK(td->submissions[3].order.direction() != place_order_t::OPEN);

    ts->resume_trading();
    ts->submit_order(make_order("rb1705", 1, 3500.0), strategy);
    ts->wait_idle();
    CHECK(td->submissions.size() == 5);
    CHECK_FALSE(ts->account_status().halted);
}

TEST_CASE("trade_server halts on the daily loss limit from a capital report", "[trade][account_guard]")
{
    config_t::init_conf();
    auto td = make_shared<scripted_td_t>();
    auto ts = trade_server_t::new_trade_server_with_config(td, [] { return guarded(R"(, "max_daily_loss": 1000)"); });
    auto strategy = make_shared<collector_t>();

    ts->submit_order(make_order("rb1705", 1, 3500.0), strategy);
    ts->wait_idle();
    td->report(0, order_result_t::ACCEPT, 0, 0);
    ts->wait_idle();

    auto small_loss = capital_with_pnl(-200.0, -300.0, 50.0);
    msg_t first{ msg_t::CUSCAP_STS, &small_loss };
    ts->recv(first);
    ts->wait_idle();
    CHECK_FALSE(ts->account_status().halted);
    CHECK(td->cancels.empty());

    auto big_loss = capital_with_pnl(-700.0, -300.0, 50.0);
    msg_t second{ msg_t::CUSCAP_STS, &big_loss };
    ts->recv(second);
    ts->wait_idle();
    const auto status = ts->account_status();
    CHECK(status.halted);
    REQUIRE(status.daily_pnl.has_value());
    CHECK(*status.daily_pnl == Approx(-1050.0));
    CHECK(td->cancels.size() == 1);

    ts->submit_order(make_order("rb1705", 1, 3500.0), strategy);
    ts->wait_idle();
    CHECK(last_reason(*strategy) == order_result_t::TRADING_HALTED);
}

TEST_CASE("order and cancel counts survive a restart through the order journal", "[trade][account_guard][journal]")
{
    config_t::init_conf();
    const string path = "account_guard_test_" + to_string(::getpid()) + ".log";
    std::remove(path.c_str());
    const auto config = [] { return guarded(R"(, "max_orders": { "rb": 3 })"); };

    {
        auto td = make_shared<scripted_td_t>();
        auto ts = trade_server_t::new_trade_server_with_config(td, config);
        REQUIRE(ts->open_journal(path));
        auto strategy = make_shared<collector_t>();
        const auto first = ts->submit_order(make_order("rb1705", 1, 3500.0), strategy);
        ts->submit_order(make_order("rb1705", 1, 3500.0), strategy);
        ts->wait_idle();
        td->report(0, order_result_t::ACCEPT, 0, 0);
        ts->wait_idle();
        cancel(ts, first, strategy);
        td->report(0, order_result_t::CANCEL, 0, 1);
        td->report(1, order_result_t::FILLED, 1, 0, 3500.0, 3500.0);
        ts->wait_idle();
    }

    auto td = make_shared<scripted_td_t>();
    auto ts = trade_server_t::new_trade_server_with_config(td, config);
    REQUIRE(ts->open_journal(path));
    const auto counters = ts->account_status().counters.at("rb1705");
    CHECK(counters.orders == 2);
    CHECK(counters.cancels == 1);

    auto strategy = make_shared<collector_t>();
    ts->submit_order(make_order("rb1705", 1, 3500.0), strategy);
    ts->submit_order(make_order("rb1705", 1, 3500.0), strategy);
    ts->wait_idle();
    CHECK(td->submissions.size() == 1);
    CHECK(last_reason(*strategy) == order_result_t::EXCEED_ORDER_LIMIT);
    std::remove(path.c_str());
}
