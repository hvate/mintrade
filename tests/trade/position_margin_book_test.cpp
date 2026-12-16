/*
 * position_book_t / margin_book_t：柜台持仓汇总、盘中持仓对账（连续两次才算）、策略持仓均价、
 * 保证金率 / 成交保证金、启动资金快照定预算、盘中资金对账的连续计数。
 */

#include "config_fake.h"
#include <protobuf/query_t.pb.h>
#include <ploutus/trade/ledger/margin_book_t.h>
#include <ploutus/trade/ledger/position_book_t.h>

#include <cmath>
#include <string>
#include <catch.hpp>

using namespace ploutus::trade;
using ploutus::protobuf::query_position_t;
using ploutus::protobuf::query_customercapital_t;

namespace
{
    void add_row(query_position_t& query, const std::string& contract, int64_t today, int64_t yesterday, double use_margin = NAN)
    {
        auto* info = query.add_info();
        info->set_contract(contract);
        info->set_todayposition(today);
        info->set_ydposition(yesterday);
        if (std::isfinite(use_margin)) info->set_usemargin(use_margin);
    }

    position_book_t::reported_map_t reported(int64_t long_qty, int64_t short_qty, const std::string& contract = "rb1705")
    {
        query_position_t query;
        if (long_qty != 0) add_row(query, contract, long_qty, 0);

        if (short_qty != 0) add_row(query, contract, short_qty, 0);

        return position_book_t::aggregate(query);
    }

    query_customercapital_t capital(double available, double curr_margin, double frozen_margin)
    {
        query_customercapital_t result;
        auto* info = result.add_info();
        info->set_availablecapital(available);
        info->set_currmargin(curr_margin);
        info->set_frozonmargin(frozen_margin);
        return result;
    }
} // namespace

TEST_CASE("position book aggregates counter rows by contract", "[trade][position_book]")
{
    query_position_t query;
    add_row(query, "rb1705", 2, 3, 1000.0);     // 多头：今 2、昨 3
    add_row(query, "rb1705", -1, -4, 500.0);    // 空头：今 1、昨 4
    add_row(query, "cu1701", 1, 0);             // 没给 UseMargin
    add_row(query, "", 9, 9);                   // 没合约的行忽略
    query.mutable_info(0)->set_marginratebymoney(0.10);
    query.mutable_info(1)->set_marginratebymoney(0.12);

    const auto result = position_book_t::aggregate(query);
    REQUIRE(result.size() == 2u);
    const auto& rb = result.at("rb1705");
    CHECK(rb.position.bought == 2);
    CHECK(rb.position.bought_yesterday == 3);
    CHECK(rb.position.shorten == -1);
    CHECK(rb.position.shorten_yesterday == -4);
    CHECK(rb.position.long_margin == Approx(1000.0));
    CHECK(rb.position.short_margin == Approx(500.0));
    CHECK(rb.position.long_margin_known);
    CHECK(rb.rate_by_money == Approx(0.12));   // 同一合约多行取大
    CHECK_FALSE(result.at("cu1701").position.long_margin_known);
}

TEST_CASE("position book reports a contract only after two consecutive mismatches", "[trade][position_book]")
{
    position_book_t book;
    book.at("rb1705").bought = 3;
    book.at("rb1705").shorten = -1;

    // 一致
    auto check = book.check(reported(3, -1));
    CHECK(check.checked);
    CHECK(check.contracts == 1u);
    CHECK(check.mismatches.empty());

    // 第一次对不上不报（可能是成交回报和查询时点错开）
    check = book.check(reported(2, -1));
    CHECK(check.mismatches.empty());

    // 第二次还对不上才报
    check = book.check(reported(2, -1));
    REQUIRE(check.mismatches.size() == 1u);
    const auto& row = check.mismatches.front();
    CHECK(row.contract == "rb1705");
    CHECK(row.ledger_long == 3);
    CHECK(row.ledger_short == -1);
    CHECK(row.counter_long == 2);
    CHECK(row.counter_short == -1);
    CHECK(row.checks == 2);

    // 第三次接着报，次数累加
    check = book.check(reported(2, -1));
    REQUIRE(check.mismatches.size() == 1u);
    CHECK(check.mismatches.front().checks == 3);

    // 对上一次就清零，之后再对不上又要连续两次
    CHECK(book.check(reported(3, -1)).mismatches.empty());
    CHECK(book.check(reported(2, -1)).mismatches.empty());
    CHECK(book.check(reported(2, -1)).mismatches.size() == 1u);
}

TEST_CASE("position book compares contracts held on only one side", "[trade][position_book]")
{
    position_book_t book;
    book.at("rb1705").bought_yesterday = 2;
    book.at("cu1701");   // 空仓记录不参与比对

    // 柜台在别的合约上有仓、账本这个合约的仓柜台没有
    const auto counter = reported(0, -5, "ag1706");
    auto check = book.check(counter);
    CHECK(check.contracts == 2u);
    CHECK(check.mismatches.empty());

    check = book.check(counter);
    REQUIRE(check.mismatches.size() == 2u);
    CHECK(check.mismatches[0].contract == "ag1706");
    CHECK(check.mismatches[0].ledger_short == 0);
    CHECK(check.mismatches[0].counter_short == -5);
    CHECK(check.mismatches[1].contract == "rb1705");
    CHECK(check.mismatches[1].ledger_long == 2);
    CHECK(check.mismatches[1].counter_long == 0);

    // 两边都空仓：没有可比的合约
    position_book_t empty;
    const auto none = empty.check({});
    CHECK(none.checked);
    CHECK(none.contracts == 0u);
}

TEST_CASE("position book tracks strategy positions with average price", "[trade][position_book]")
{
    position_book_t book;
    CHECK(book.strategy_position(1, "rb1705").volume == 0);
    CHECK(std::isnan(book.strategy_position(1, "rb1705").avg_filled_price));

    book.apply_strategy_fill(1, "rb1705", 2, 100.0);
    book.apply_strategy_fill(1, "rb1705", 2, 110.0);   // 同向加仓：加权平均
    CHECK(book.strategy_position(1, "rb1705").volume == 4);
    CHECK(book.strategy_position(1, "rb1705").avg_filled_price == Approx(105.0));

    book.apply_strategy_fill(1, "rb1705", -1, 120.0);  // 减仓：均价不变
    CHECK(book.strategy_position(1, "rb1705").volume == 3);
    CHECK(book.strategy_position(1, "rb1705").avg_filled_price == Approx(105.0));

    book.apply_strategy_fill(1, "rb1705", -5, 90.0);   // 穿过 0：按成交价重新开始
    CHECK(book.strategy_position(1, "rb1705").volume == -2);
    CHECK(book.strategy_position(1, "rb1705").avg_filled_price == Approx(90.0));

    book.apply_strategy_fill(1, "rb1705", 2, 95.0);    // 平完
    CHECK(book.strategy_position(1, "rb1705").volume == 0);
    CHECK(std::isnan(book.strategy_position(1, "rb1705").avg_filled_price));

    // 不同策略分开记
    book.set_strategy_position(2, "rb1705", strategy_position_state_t{ 7, 101.0 });
    CHECK(book.strategy_position(2, "rb1705").volume == 7);
    CHECK(book.strategy_position(1, "rb1705").volume == 0);
}

TEST_CASE("margin book rates, fill margin and budget from config or capital snapshot", "[trade][margin_book]")
{
    fake::config_t::init_conf();   // rb → rb1705，乘数 19

    margin_book_t book;
    risk_config_t config;
    config.margin_rate["rb1705"] = 0.14;
    book.reload(config);
    CHECK_FALSE(book.budget_from_conf());
    CHECK(book.budget() == 0.0);
    CHECK(book.rate("rb1705") == Approx(0.14));
    CHECK(book.rate("cu1701") == -1.0);   // 没配

    bool valued = false;
    CHECK(book.fill_margin("rb1705", -2, 3000.0, valued) == Approx(2 * 3000.0 * 0.14 * 19));
    CHECK(valued);
    CHECK(book.fill_margin("cu1701", 1, 3000.0, valued) == 0.0);
    CHECK_FALSE(valued);

    // 预算不来自配置：取 柜台可用 + 账本已占用
    book.apply_capital_snapshot(capital(10000.0, 0.0, 0.0), 2500.0);
    CHECK(book.budget() == Approx(12500.0));
    book.adjust_budget(-500);
    CHECK(book.budget() == Approx(12000.0));

    // 配置了 total_margin：快照不改预算
    config.total_margin = 50000.0;
    book.reload(config);
    CHECK(book.budget_from_conf());
    book.apply_capital_snapshot(capital(10000.0, 0.0, 0.0), 2500.0);
    CHECK(book.budget() == Approx(50000.0));

    // 整表替换：删掉的合约回到 -1
    config.margin_rate.clear();
    book.reload(config);
    CHECK(book.rate("rb1705") == -1.0);
}

TEST_CASE("margin book capital check counts consecutive mismatches and shortfalls", "[trade][margin_book]")
{
    margin_book_t book;
    risk_config_t config;
    config.total_margin = 100000.0;
    config.capital_check_tolerance = 0.05;
    book.reload(config);

    // 没有资金行：不对账
    CHECK_FALSE(book.check_capital(query_customercapital_t{}, 0.0).checked);

    // 账本 10000，柜台 9800 + 100：差 100，在 5% 容差内；余量 90000 ≤ 可用 95000
    auto check = book.check_capital(capital(95000.0, 9800.0, 100.0), 10000.0);
    CHECK(check.checked);
    CHECK(check.ctp_margin == Approx(9900.0));
    CHECK(check.ledger_headroom == Approx(90000.0));
    CHECK(check.margin_mismatch_checks == 0);
    CHECK(check.headroom_shortfall_checks == 0);

    // 柜台占用 20000：超差；可用 50000 < 余量 90000 − 容差 5000：余量不足
    check = book.check_capital(capital(50000.0, 20000.0, 0.0), 10000.0);
    CHECK(check.margin_mismatch_checks == 1);
    CHECK(check.headroom_shortfall_checks == 1);
    check = book.check_capital(capital(50000.0, 20000.0, 0.0), 10000.0);
    CHECK(check.margin_mismatch_checks == 2);
    CHECK(check.headroom_shortfall_checks == 2);

    // 恢复后清零
    check = book.check_capital(capital(95000.0, 10000.0, 0.0), 10000.0);
    CHECK(check.margin_mismatch_checks == 0);
    CHECK(check.headroom_shortfall_checks == 0);

    // 柜台不给 CurrMargin（非 CTP）：跳过保证金比对
    query_customercapital_t no_margin;
    no_margin.add_info()->set_availablecapital(95000.0);
    check = book.check_capital(no_margin, 10000.0);
    CHECK(std::isnan(check.ctp_margin));
    CHECK(check.margin_mismatch_checks == 0);
}
