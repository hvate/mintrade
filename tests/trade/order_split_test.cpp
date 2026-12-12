/*
 * Unit tests for reversal order splitting: direction_rule_t legs and the trade_server_t parent / child orders.
 */

#include "config_fake.h"

#include <protobuf/order_t.pb.h>
#include <protobuf/query_t.pb.h>
#include <ploutus/trade/trade_server_t.h>
#include <ploutus/pricer/strategy/order_handler_t.h>
#include <ploutus/pricer/strategy/position_monitor_t.h>

#include <cmath>
#include <memory>
#include <string>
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
    class split_collector_t final : public receptor_i
    {
        public:
            void recv(const msg_t& msg) override
            {
                if (msg.type == msg_t::ORD_STS)
                {
                    results.push_back(*static_cast<const order_result_t*>(msg.buf));
                }
            }

            vector<order_result_t> results;
    };

    // 柜台：记下报单和撤单，回报由测试按需推送
    class split_td_t final : public sender_i
    {
        public:
            struct submission_t
            {
                place_order_t order;
                weak_ptr<receptor_i> receptor;
                uint64_t td_id = 0;
            };

            void send(msg_t& request, shared_ptr<receptor_i> receptor) override
            {
                if (request.type == msg_t::PLC_ORD)
                {
                    submissions.push_back({ *static_cast<const place_order_t*>(request.buf), receptor, 0 });
                    submissions.back().td_id = 900 + submissions.size();
                }
                else if (request.type == msg_t::ABT_ORD)
                {
                    cancels.push_back(*static_cast<const cancel_order_t*>(request.buf));
                }
            }

            // 按第 index 笔报单推一条回报：filled / canceled 为不带符号的累计手数
            void report(const size_t index, const order_result_t::status_t status, const int64_t filled, const int64_t canceled,
                        const double price = 0.0, const double avg_px = 0.0)
            {
                const auto& submitted = submissions.at(index);
                const auto receptor = submitted.receptor.lock();
                REQUIRE(receptor != nullptr);
                const auto& order = submitted.order;
                const int64_t sign = order.volume() > 0 ? 1 : -1;
                order_result_t result;
                result.set_local_id(submitted.td_id);
                result.set_contract(order.contract());
                result.set_exchange_id("E" + to_string(submitted.td_id));
                result.set_status(status);
                result.set_done(status == order_result_t::FILLED || status == order_result_t::CANCEL
                    || status == order_result_t::REJECT);
                result.set_direction(order.direction());
                result.set_time_condition(order.time_condition());
                result.set_target_px(order.price());
                result.set_target_vo(order.volume());
                result.set_filled_volume(filled * sign);
                result.set_cancel_volume(canceled * sign);
                result.set_remain_volume(order.volume() - (filled + canceled) * sign);
                if (price > 0.0)
                {
                    result.set_price(price);
                }

                if (avg_px > 0.0)
                {
                    result.set_avg_filled_px(avg_px);
                }
                result.set_timestamp(++clock_);
                receptor->recv(msg_t{ msg_t::ORD_STS, &result });
            }

            void cancel_rejected(const size_t index)
            {
                const auto& submitted = submissions.at(index);
                const auto receptor = submitted.receptor.lock();
                REQUIRE(receptor != nullptr);
                order_result_t result;
                result.set_local_id(submitted.td_id);
                result.set_contract(submitted.order.contract());
                result.set_exchange_id("E" + to_string(submitted.td_id));
                result.set_status(order_result_t::CANCEL_REJECTED);
                result.set_done(false);
                result.set_direction(submitted.order.direction());
                result.set_time_condition(submitted.order.time_condition());
                result.set_target_px(submitted.order.price());
                result.set_target_vo(submitted.order.volume());
                result.set_filled_volume(0);
                result.set_cancel_volume(0);
                result.set_remain_volume(submitted.order.volume());
                result.set_timestamp(++clock_);
                receptor->recv(msg_t{ msg_t::ORD_STS, &result });
            }

            vector<submission_t> submissions;
            vector<cancel_order_t> cancels;

        private:
            uint64_t clock_ = 1000;
    };

    place_order_t make_split_order(const int64_t volume, const double price, const place_order_t::time_condition_t condition)
    {
        place_order_t order;
        order.set_contract("rb1705");
        order.set_volume(volume);
        order.set_price(price);
        order.set_time_condition(condition);
        return order;
    }

    // risk.conf 用 close_order=policy；保证金预算够大，规则链不会因保证金把订单改成平仓
    void load_split_risk(const int policy)
    {
        config_t::init_conf();
        const string risk = R"({
            "total_margin": 10000000,
            "default_max_net_size": 100,
            "default_max_size": 100,
            "close_order": { "rb": )" + to_string(policy) + R"( },
            "margin": { "rb": 0.14 }
        })";
        config_t::_load_conf("risk", risk.c_str());
    }

    // 柜台持仓快照：多头今仓 today 手、昨仓 yesterday 手
    void apply_long_position(const shared_ptr<trade_server_t>& ts, const int64_t today, const int64_t yesterday)
    {
        query_position_t position;
        position.set_succeed(true);
        auto* info = position.add_info();
        info->set_contract("rb1705");
        info->set_todayposition(today);
        info->set_position(today + yesterday);
        info->set_usemargin(static_cast<double>(today + yesterday) * 100.0 * 0.14 * 19.0);
        ts->recv(msg_t{ msg_t::POS_STS, &position });
        ts->wait_idle();
    }

    void cancel_parent(const shared_ptr<trade_server_t>& ts, const shared_ptr<receptor_i>& strategy, const uint64_t id)
    {
        cancel_order_t cancel;
        cancel.set_local_id(id);
        msg_t request{ msg_t::ABT_ORD, &cancel };
        ts->send(request, strategy);
        ts->wait_idle();
    }

    ledger_view_t long_view()
    {
        ledger_view_t view;
        view.margin_budget = 1e9;
        view.margin_rate = 0.1;
        view.multiplier = 10.0;
        view.pos.bought_yesterday = 1;
        view.pos.bought = 2;
        return view;
    }

    struct leg_check_t
    {
        place_order_t::direction_t direction;
        int64_t volume;
    };

    void require_legs(const vector<order_leg_t>& legs, const vector<leg_check_t>& expected)
    {
        REQUIRE(legs.size() == expected.size());
        for (size_t i = 0; i < legs.size(); ++i)
        {
            CHECK(legs[i].direction == expected[i].direction);
            CHECK(legs[i].volume == expected[i].volume);
        }
    }
} // namespace

TEST_CASE("direction rule splits a reversal into close legs and an open leg by close policy", "[trade][split]")
{
    ledger_view_t view = long_view();   // 多头昨仓 1、今仓 2
    auto order = make_split_order(-5, 100.0, place_order_t::GFD);
    const order_context_t context{ order, view };
    const direction_rule_t rule;
    const auto check = [&](const close_policy_t policy)
    {
        view.close_policy = policy;
        decision_state_t state;
        REQUIRE(rule.check(context, state).accept());
        return state;
    };

    // 3 有今仓就平今：今仓 2 手平不完 5 手，平今 2 手、开空 3 手
    auto state = check(close_policy_t::close_today_first);
    CHECK(state.direction == place_order_t::OPEN);
    require_legs(state.legs, { { place_order_t::CLOSE_TODAY, -2 }, { place_order_t::OPEN, -3 } });

    // 2 今日未开过仓就平昨：平昨 1 手、开空 4 手；开过仓则整笔开
    state = check(close_policy_t::close_yesterday_first);
    require_legs(state.legs, { { place_order_t::CLOSE_YESTERDAY, -1 }, { place_order_t::OPEN, -4 } });
    view.pos.already_open = true;
    state = check(close_policy_t::close_yesterday_first);
    CHECK(state.legs.empty());
    CHECK(state.direction == place_order_t::OPEN);
    view.pos.already_open = false;

    // 0 / 1 保证金够时照旧开仓（锁仓）；不够时按顺序平两个桶、剩下的开
    state = check(close_policy_t::margin_short_yesterday_first);
    CHECK(state.legs.empty());
    CHECK(state.direction == place_order_t::OPEN);
    view.margin_budget = 0.0;
    state = check(close_policy_t::margin_short_yesterday_first);
    require_legs(state.legs, { { place_order_t::CLOSE_YESTERDAY, -1 }, { place_order_t::CLOSE_TODAY, -2 }, { place_order_t::OPEN, -2 } });
    state = check(close_policy_t::margin_short_today_first);
    require_legs(state.legs, { { place_order_t::CLOSE_TODAY, -2 }, { place_order_t::CLOSE_YESTERDAY, -1 }, { place_order_t::OPEN, -2 } });

    // 两个桶刚好平完：只有平仓段，父单方向记为 CLOSE
    order.set_volume(-3);
    state = check(close_policy_t::margin_short_yesterday_first);
    CHECK(state.direction == place_order_t::CLOSE);
    require_legs(state.legs, { { place_order_t::CLOSE_YESTERDAY, -1 }, { place_order_t::CLOSE_TODAY, -2 } });

    // 一个桶平得完整笔：不拆，和原来一样
    order.set_volume(-2);
    state = check(close_policy_t::close_today_first);
    CHECK(state.legs.empty());
    CHECK(state.direction == place_order_t::CLOSE_TODAY);

    // 10 按策略指定：不拆
    order.set_volume(-5);
    state = check(close_policy_t::as_requested);
    CHECK(state.legs.empty());
    CHECK(state.direction == place_order_t::OPEN);

    // 在途平仓占掉的仓位不能再平；不允许平今时今仓不可用
    view.margin_budget = 1e9;
    view.pos.selling = -1;
    state = check(close_policy_t::close_today_first);
    require_legs(state.legs, { { place_order_t::CLOSE_TODAY, -1 }, { place_order_t::OPEN, -4 } });
    view.pos.selling = 0;
    view.allow_close_today = false;
    state = check(close_policy_t::close_today_first);
    CHECK(state.legs.empty());
    CHECK(state.direction == place_order_t::OPEN);
    view.allow_close_today = true;

    // 买方向：空头今仓 2 手，买 3 手 → 平今 2、开多 1
    view.pos = position_snapshot_t{};
    view.pos.shorten = -2;
    order.set_volume(3);
    state = check(close_policy_t::close_today_first);
    require_legs(state.legs, { { place_order_t::CLOSE_TODAY, 2 }, { place_order_t::OPEN, 1 } });
}

TEST_CASE("explicit close is split across yesterday and today positions when neither covers it", "[trade][split]")
{
    ledger_view_t view = long_view();
    view.pos.bought = 3;
    auto order = make_split_order(-4, 100.0, place_order_t::GFD);
    order.set_direction(place_order_t::CLOSE);
    const order_context_t context{ order, view };
    const direction_rule_t rule;

    decision_state_t state;
    REQUIRE(rule.check(context, state).accept());
    CHECK(state.direction == place_order_t::CLOSE);
    require_legs(state.legs, { { place_order_t::CLOSE_YESTERDAY, -1 }, { place_order_t::CLOSE_TODAY, -3 } });

    // 合起来也不够：拒单；CLOSE_TODAY / CLOSE_YESTERDAY 不拆
    order.set_volume(-5);
    CHECK(rule.check(context, state).reason() == order_result_t::POSITION_MISMATCH);
    order.set_volume(-4);
    order.set_direction(place_order_t::CLOSE_TODAY);
    CHECK(rule.check(context, state).reason() == order_result_t::POSITION_MISMATCH);
}

TEST_CASE("position and margin limits only count the opening leg of a split order", "[trade][split]")
{
    rule_chain_t chain;
    chain.add(make_unique<price_limit_rule_t>());
    chain.add(make_unique<direction_rule_t>());
    chain.add(make_unique<max_size_rule_t>());
    chain.add(make_unique<margin_rule_t>());
    chain.add(make_unique<self_trade_rule_t>());

    // 多头今仓 2 手、保证金 200；开空 3 手保证金 300 放得下，5 手要 500 放不下
    ledger_view_t view;
    view.close_policy = close_policy_t::margin_short_yesterday_first;
    view.margin_rate = 0.1;
    view.multiplier = 10.0;
    view.margin_budget = 400.0;
    view.pos.bought = 2;
    view.pos.long_margin = 200.0;
    view.pos.margin_cost = 200.0;
    view.total_margin_cost = 200.0;
    view.max_size = 100;
    view.max_net_size = 100;
    auto order = make_split_order(-5, 100.0, place_order_t::GFD);
    const order_context_t context{ order, view };

    // 以前：今仓平不完 → 整笔开空 5 手 → 保证金不够拒单。现在平今 2、开空 3
    auto decision = chain.check(context);
    REQUIRE(decision.accept());
    require_legs(decision.legs(), { { place_order_t::CLOSE_TODAY, -2 }, { place_order_t::OPEN, -3 } });
    CHECK(decision.open_volume(order.volume()) == -3);

    // 开仓段 5 手：保证金不够，拒单时带着算出的拆法
    order.set_volume(-7);
    decision = chain.check(context);
    REQUIRE_FALSE(decision.accept());
    CHECK(decision.reason() == order_result_t::EXCEED_MARGIN);
    require_legs(decision.legs(), { { place_order_t::CLOSE_TODAY, -2 }, { place_order_t::OPEN, -5 } });

    // 单边上限只看开仓段：上限 3 时开空 3 手可以、5 手不行
    view.max_size = 3;
    order.set_volume(-5);
    CHECK(chain.check(context).accept());
    order.set_volume(-7);
    CHECK(chain.check(context).reason() == order_result_t::EXCEED_MAX_POS);

    // 净持仓上限仍按整笔：多 2 卖 5 → 净 -3
    view.max_size = 100;
    view.margin_budget = 1e9;
    view.max_net_size = 2;
    order.set_volume(-5);
    CHECK(chain.check(context).reason() == order_result_t::EXCEED_MAX_POS);
}

TEST_CASE("trade server places a split order as child orders and reports one parent order", "[trade][trade_server][split]")
{
    load_split_risk(3);
    auto td = make_shared<split_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto strategy = make_shared<split_collector_t>();
    apply_long_position(ts, 2, 0);

    const auto parent = ts->submit_order(make_split_order(-5, 100.0, place_order_t::GFD), strategy);
    ts->wait_idle();
    REQUIRE(parent != 0);
    REQUIRE(td->submissions.size() == 2);
    CHECK(td->submissions[0].order.direction() == place_order_t::CLOSE_TODAY);
    CHECK(td->submissions[0].order.volume() == -2);
    CHECK(td->submissions[1].order.direction() == place_order_t::OPEN);
    CHECK(td->submissions[1].order.volume() == -3);
    CHECK(strategy->results.empty());
    CHECK(ts->strategy_inflight_volume("rb1705", strategy) == -5);

    // 第一笔子单确认 → 父单 ACCEPT；第二笔的 ACCEPT 不再重复
    td->report(0, order_result_t::ACCEPT, 0, 0);
    td->report(1, order_result_t::ACCEPT, 0, 0);
    ts->wait_idle();
    REQUIRE(strategy->results.size() == 1);
    const auto& accept = strategy->results.back();
    CHECK(accept.local_id() == parent);
    CHECK(accept.status() == order_result_t::ACCEPT);
    CHECK_FALSE(accept.done());
    CHECK(accept.target_vo() == -5);
    CHECK(accept.remain_volume() == -5);
    CHECK(accept.direction() == place_order_t::OPEN);

    // 平今成交 1 手、开仓 3 手全成：父单逐条报增量
    td->report(0, order_result_t::PARTIAL, 1, 0, 100.5, 100.5);
    td->report(1, order_result_t::FILLED, 3, 0, 99.0, 99.0);
    ts->wait_idle();
    REQUIRE(strategy->results.size() == 3);
    const auto& first_fill = strategy->results[1];
    CHECK(first_fill.status() == order_result_t::PARTIAL);
    CHECK(first_fill.volume() == -1);
    CHECK(first_fill.price() == 100.5);
    CHECK(first_fill.filled_volume() == -1);
    CHECK(first_fill.remain_volume() == -4);
    const auto& second_fill = strategy->results[2];
    CHECK(second_fill.status() == order_result_t::PARTIAL);
    CHECK_FALSE(second_fill.done());
    CHECK(second_fill.volume() == -3);
    CHECK(second_fill.price() == 99.0);
    CHECK(second_fill.filled_volume() == -4);
    CHECK(second_fill.remain_volume() == -1);

    // 平今剩下 1 手撤掉：父单完结，成交均价按两段加权
    td->report(0, order_result_t::CANCEL, 1, 1, 0.0, 100.5);
    ts->wait_idle();
    REQUIRE(strategy->results.size() == 4);
    const auto& last = strategy->results.back();
    CHECK(last.done());
    CHECK(last.status() == order_result_t::CANCEL);
    CHECK(last.volume() == 0);
    CHECK(last.cancel() == -1);
    CHECK(last.filled_volume() == -4);
    CHECK(last.cancel_volume() == -1);
    CHECK(last.remain_volume() == 0);
    CHECK(std::fabs(last.avg_filled_px() - 99.375) < 1e-9);

    int64_t volume_sum = 0;
    int64_t cancel_sum = 0;
    for (const auto& report : strategy->results)
    {
        CHECK(report.local_id() == parent);
        volume_sum += report.volume();
        cancel_sum += report.cancel();
    }
    CHECK(volume_sum == -4);
    CHECK(cancel_sum == -1);
    CHECK(ts->strategy_position("rb1705", strategy).volume == -4);
    CHECK(ts->strategy_inflight_volume("rb1705", strategy) == 0);
    CHECK_FALSE(ts->has_receptor_for_test(parent));

    // 账本：多头今仓剩 1 手、空头今仓 3 手。再卖 2 手 → 平今 1、开空 1
    td->submissions.clear();
    ts->submit_order(make_split_order(-2, 100.0, place_order_t::GFD), strategy);
    ts->wait_idle();
    REQUIRE(td->submissions.size() == 2);
    CHECK(td->submissions[0].order.direction() == place_order_t::CLOSE_TODAY);
    CHECK(td->submissions[0].order.volume() == -1);
    CHECK(td->submissions[1].order.volume() == -1);
}

TEST_CASE("cancelling a split order cancels every live child order", "[trade][trade_server][split]")
{
    load_split_risk(3);
    auto td = make_shared<split_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto strategy = make_shared<split_collector_t>();
    auto stranger = make_shared<split_collector_t>();
    apply_long_position(ts, 2, 0);

    const auto parent = ts->submit_order(make_split_order(-5, 100.0, place_order_t::GFD), strategy);
    ts->wait_idle();
    REQUIRE(td->submissions.size() == 2);
    td->report(0, order_result_t::ACCEPT, 0, 0);
    ts->wait_idle();

    // 别的策略撤不了
    cancel_parent(ts, stranger, parent);
    REQUIRE(stranger->results.size() == 1);
    CHECK(stranger->results.back().status() == order_result_t::REJECT);
    CHECK(td->cancels.empty());

    // 已确认的子单马上撤；没确认的等确认后再撤；重复撤单不重发
    cancel_parent(ts, strategy, parent);
    REQUIRE(td->cancels.size() == 1);
    CHECK(td->cancels[0].local_id() == td->submissions[0].td_id);
    CHECK(td->cancels[0].exchange_id() == "E" + to_string(td->submissions[0].td_id));
    cancel_parent(ts, strategy, parent);
    CHECK(td->cancels.size() == 1);
    td->report(1, order_result_t::ACCEPT, 0, 0);
    ts->wait_idle();
    REQUIRE(td->cancels.size() == 2);
    CHECK(td->cancels[1].local_id() == td->submissions[1].td_id);

    // 一笔子单拒撤：父单报拒撤，策略可以再撤，只重发这一笔
    td->cancel_rejected(0);
    ts->wait_idle();
    REQUIRE(strategy->results.back().status() == order_result_t::CANCEL_REJECTED);
    CHECK(strategy->results.back().local_id() == parent);
    CHECK(strategy->results.back().volume() == 0);
    cancel_parent(ts, strategy, parent);
    REQUIRE(td->cancels.size() == 3);
    CHECK(td->cancels[2].local_id() == td->submissions[0].td_id);

    // 两笔都撤掉：父单先报部分撤单，最后完结
    td->report(1, order_result_t::CANCEL, 0, 3);
    ts->wait_idle();
    CHECK(strategy->results.back().status() == order_result_t::PARTIAL);
    CHECK_FALSE(strategy->results.back().done());
    CHECK(strategy->results.back().cancel() == -3);
    td->report(0, order_result_t::CANCEL, 0, 2);
    ts->wait_idle();
    const auto& last = strategy->results.back();
    CHECK(last.done());
    CHECK(last.status() == order_result_t::CANCEL);
    CHECK(last.cancel() == -2);
    CHECK(last.cancel_volume() == -5);
    CHECK(last.filled_volume() == 0);
    CHECK(ts->strategy_inflight_volume("rb1705", strategy) == 0);
}

TEST_CASE("a split order is rejected as a whole only when every child order is rejected", "[trade][trade_server][split]")
{
    load_split_risk(3);
    auto td = make_shared<split_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    auto strategy = make_shared<split_collector_t>();
    apply_long_position(ts, 2, 0);

    // 两笔都被柜台拒：只给策略一条 REJECT
    const auto rejected = ts->submit_order(make_split_order(-5, 100.0, place_order_t::GFD), strategy);
    ts->wait_idle();
    REQUIRE(td->submissions.size() == 2);
    td->report(0, order_result_t::REJECT, 0, 2);
    ts->wait_idle();
    CHECK(strategy->results.empty());
    td->report(1, order_result_t::REJECT, 0, 3);
    ts->wait_idle();
    REQUIRE(strategy->results.size() == 1);
    CHECK(strategy->results.back().local_id() == rejected);
    CHECK(strategy->results.back().status() == order_result_t::REJECT);
    CHECK(strategy->results.back().done());
    CHECK(strategy->results.back().target_vo() == -5);
    CHECK(ts->strategy_inflight_volume("rb1705", strategy) == 0);

    // 占用都已释放：今仓 2 手仍可平
    strategy->results.clear();
    td->submissions.clear();
    const auto partly = ts->submit_order(make_split_order(-5, 100.0, place_order_t::GFD), strategy);
    ts->wait_idle();
    REQUIRE(td->submissions.size() == 2);
    CHECK(td->submissions[0].order.volume() == -2);

    // 只有平今被拒：撤单量并进下一条父单回报，最后按 CANCEL 结束
    td->report(0, order_result_t::REJECT, 0, 2);
    ts->wait_idle();
    CHECK(strategy->results.empty());
    td->report(1, order_result_t::ACCEPT, 0, 0);
    ts->wait_idle();
    REQUIRE(strategy->results.size() == 1);
    CHECK(strategy->results.back().status() == order_result_t::PARTIAL);
    CHECK(strategy->results.back().cancel() == -2);
    CHECK(strategy->results.back().remain_volume() == -3);
    td->report(1, order_result_t::FILLED, 3, 0, 99.0, 99.0);
    ts->wait_idle();
    const auto& last = strategy->results.back();
    CHECK(last.local_id() == partly);
    CHECK(last.done());
    CHECK(last.status() == order_result_t::CANCEL);
    CHECK(last.filled_volume() == -3);
    CHECK(last.cancel_volume() == -2);
    CHECK(last.volume() == -3);
}

TEST_CASE("order handler books a split reversal like one order", "[trade][trade_server][split]")
{
    load_split_risk(3);
    auto td = make_shared<split_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    apply_long_position(ts, 2, 0);
    auto pm = make_shared<ploutus::pricer::strategy::position_monitor_t>("rb1705", "fixed", 0.0, 1.0, 19.0);
    auto handler = make_shared<ploutus::pricer::strategy::order_handler_t>("rb1705", "oh_split", 1.0, pm, ts, nullptr);
    handler->subscribe();
    ts->wait_idle();

    handler->gfd_limit_order(1, -5, 3500.0);
    ts->wait_idle();
    REQUIRE(td->submissions.size() == 2);
    td->report(0, order_result_t::ACCEPT, 0, 0);
    td->report(1, order_result_t::ACCEPT, 0, 0);
    ts->wait_idle();
    REQUIRE(handler->has_ask());

    td->report(0, order_result_t::FILLED, 2, 0, 3500.0, 3500.0);
    ts->wait_idle();
    CHECK(handler->get_position().current_position == -2);
    REQUIRE(handler->has_ask());

    td->report(1, order_result_t::PARTIAL, 1, 0, 3499.0, 3499.0);
    td->report(1, order_result_t::CANCEL, 1, 2, 0.0, 3499.0);
    ts->wait_idle();
    CHECK_FALSE(handler->has_ask());
    CHECK(handler->get_position().current_position == -3);
    CHECK(handler->get_position().theo_position == 0);
    CHECK(ts->strategy_position("rb1705", handler).volume == -3);
}
