/*
 * risk_config_t：risk.conf 解析，以及同一进程里的多个 Ts 各用各的风控配置。
 */

#include "config_fake.h"
#include "scripted_td.h"

#include <ploutus/json/json.h>
#include <ploutus/trade/risk/risk_config_t.h>
#include <ploutus/trade/server/trade_server_t.h>

#include <boost/filesystem.hpp>

#include <cstdio>
#include <fstream>
#include <limits>
#include <memory>
#include <string>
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

    const char* const k_symbol = R"({
        "rb": { "contract": "rb1705", "multiplier": 19, "max_price": 4000, "min_price": 3000 },
        "hc": { "contract": "hc1705", "multiplier": 10 }
    })";

    // 风控配置：rb 单边最多 max_size 手，保证金预算足够
    risk_config_t rb_limit(const int max_size)
    {
        return risk_config_t::parse(parse_json(R"({
            "total_margin": 10000000, "default_max_size": 100, "default_max_net_size": 100,
            "max_size": { "rb": )" + to_string(max_size) + R"( }, "margin": { "rb": 0.14 }
        })").root(), parse_json(k_symbol).root());
    }

    order_result_t::reject_reason_t first_reason(const collector_t& strategy)
    {
        REQUIRE_FALSE(strategy.results.empty());
        return strategy.results.front().reason();
    }
} // namespace

TEST_CASE("risk_config_t maps ports to contracts and keeps contract keyed positions", "[trade][risk_config]")
{
    const auto config = risk_config_t::parse(parse_json(R"({
        "total_margin": 500000,
        "default_max_size": 60, "default_max_net_size": 50,
        "capital_check_seconds": 30, "capital_check_tolerance": 0.02,
        "max_size": { "rb": 30 }, "max_net_size": { "hc": 10 },
        "margin": { "rb": 0.1, "hc": 0.12 }, "close_order": { "rb": 2 },
        "long_yesterday": { "rb1705": 3 }, "short_today": { "hc1705": -2 }
    })").root(), parse_json(k_symbol).root());

    CHECK(config.total_margin == Approx(500000.0));
    CHECK(config.default_max_size == 60);
    CHECK(config.default_max_net_size == 50);
    CHECK(config.capital_check_seconds == 30);
    CHECK(config.capital_check_tolerance == Approx(0.02));
    CHECK(config.max_size.at("rb1705") == 30);
    CHECK(config.max_net_size.at("hc1705") == 10);
    CHECK(config.margin_rate.at("hc1705") == Approx(0.12));
    CHECK(config.close_order.at("rb1705") == 2);
    REQUIRE(config.price_limits.count("rb1705") == 1);
    CHECK(config.price_limits.at("rb1705").max_price == Approx(4000.0));
    CHECK(config.price_limits.count("hc1705") == 0);   // 没配涨跌停
    CHECK(config.long_yesterday.at("rb1705") == 3);
    CHECK(config.short_today.at("hc1705") == -2);
    CHECK(config.has_conf_positions());

    // 缺的项取默认值
    const auto empty = risk_config_t::parse(parse_json("{}").root(), parse_json(k_symbol).root());
    CHECK(empty.total_margin == 0.0);
    CHECK(empty.max_size.empty());
    CHECK_FALSE(empty.has_conf_positions());
}

TEST_CASE("risk_config_t reads a risk.conf file and survives a missing one", "[trade][risk_config]")
{
    config_t::init_conf();
    const auto path = boost::filesystem::unique_path().string();
    {
        ofstream file(path);
        file << R"({ "total_margin": 20000, "max_size": { "rb": 7 } })";
    }
    const auto config = risk_config_t::from_file(path);
    remove(path.c_str());
    CHECK(config.total_margin == Approx(20000.0));
    CHECK(config.max_size.at("rb1705") == 7);   // config_fake 的 symbol：rb → rb1705

    const auto missing = risk_config_t::from_file(path);
    CHECK(missing.total_margin == 0.0);
    CHECK(missing.max_size.empty());
}

TEST_CASE("two trade servers in one process enforce their own risk configs", "[trade][risk_config]")
{
    config_t::init_conf();
    auto td_small = make_shared<scripted_td_t>();
    auto td_large = make_shared<scripted_td_t>();
    auto small = trade_server_t::new_trade_server_with_config(td_small, [] { return rb_limit(2); });
    auto large = trade_server_t::new_trade_server_with_config(td_large, [] { return rb_limit(5); });
    auto strategy_small = make_shared<collector_t>();
    auto strategy_large = make_shared<collector_t>();

    small->submit_order(make_order("rb1705", 3, 3500.0), strategy_small);
    large->submit_order(make_order("rb1705", 3, 3500.0), strategy_large);
    small->wait_idle();
    large->wait_idle();
    CHECK(first_reason(*strategy_small) == order_result_t::EXCEED_MAX_POS);
    CHECK(td_small->submissions.empty());
    CHECK(strategy_large->results.empty());
    CHECK(td_large->submissions.size() == 1);

    // 直接换一份配置：放宽到 5 手后同样的单能下
    small->reload_config(rb_limit(5));
    small->submit_order(make_order("rb1705", 3, 3500.0), strategy_small);
    small->wait_idle();
    CHECK(td_small->submissions.size() == 1);

    // 涨跌停来自配置里的 symbol：超出 4000 拒单
    large->submit_order(make_order("rb1705", 1, 4100.0), strategy_large);
    large->wait_idle();
    CHECK(first_reason(*strategy_large) == order_result_t::EXCEED_PRICE_LIMIT);
}

TEST_CASE("reload_config without arguments pulls a fresh config from the source", "[trade][risk_config]")
{
    config_t::init_conf();
    int max_size = 2;
    auto td = make_shared<scripted_td_t>();
    auto ts = trade_server_t::new_trade_server_with_config(td, [&max_size] { return rb_limit(max_size); });
    auto strategy = make_shared<collector_t>();

    ts->submit_order(make_order("rb1705", 3, 3500.0), strategy);
    ts->wait_idle();
    CHECK(first_reason(*strategy) == order_result_t::EXCEED_MAX_POS);

    max_size = 4;
    ts->reload_config();
    ts->submit_order(make_order("rb1705", 3, 3500.0), strategy);
    ts->wait_idle();
    CHECK(td->submissions.size() == 1);
}

TEST_CASE("price limits from market data override configured ones and survive reload_config", "[trade][risk_config][price_limit]")
{
    config_t::init_conf();
    auto td = make_shared<scripted_td_t>();
    auto ts = trade_server_t::new_trade_server_with_config(td, [] { return rb_limit(10); });
    auto strategy = make_shared<collector_t>();

    // 策略发来当日涨跌停 3400-3600，配置里的 3000-4000 不再用
    price_limit_t limit;
    limit.set_contract("rb1705");
    limit.set_max_price(3600.0);
    limit.set_min_price(3400.0);
    msg_t msg = { msg_t::PRC_LMT, &limit };
    ts->send(msg, nullptr);
    ts->submit_order(make_order("rb1705", 1, 3700.0), strategy);
    ts->wait_idle();
    CHECK(first_reason(*strategy) == order_result_t::EXCEED_PRICE_LIMIT);
    CHECK(td->submissions.empty());

    // 重载配置不清掉行情给的涨跌停
    ts->reload_config();
    strategy->results.clear();
    ts->submit_order(make_order("rb1705", 1, 3700.0), strategy);
    ts->wait_idle();
    CHECK(first_reason(*strategy) == order_result_t::EXCEED_PRICE_LIMIT);

    ts->submit_order(make_order("rb1705", 1, 3550.0), strategy);
    ts->wait_idle();
    CHECK(td->submissions.size() == 1);

    // 无效值（CTP 用 DBL_MAX 表示无此价）清掉行情给的，回到配置的 3000-4000
    limit.set_max_price(std::numeric_limits<double>::max());
    ts->send(msg, nullptr);
    ts->submit_order(make_order("rb1705", 1, 3700.0), strategy);
    ts->wait_idle();
    CHECK(td->submissions.size() == 2);
}
