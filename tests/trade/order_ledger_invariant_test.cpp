/*
 * 2026 Hvate
 * All rights reserved.
 *
 * order_ledger_t 记账不变量：随机的开仓 / 平今 / 部分成交 / 撤单 / 反手 / 不规范终态回报之后，
 * 在途量、在途估值、持仓保证金、合约占用始终与一个独立的简单模型一致。
 * 累计量不自洽的终态回报被拒收：订单和在途占用原样保留，等到自洽的终态回报才释放。
 */

#include "config_fake.h"
#include <protobuf/order_t.pb.h>
#include <ploutus/trade/ledger/order_ledger_t.h>

#include <cmath>
#include <map>
#include <random>
#include <vector>
#include <catch.hpp>

using namespace ploutus::trade;
using ploutus::protobuf::place_order_t;
using ploutus::protobuf::order_result_t;

namespace
{
    constexpr double k_rate = 0.14;       // config_fake: margin.rb
    constexpr double k_multiplier = 19;   // config_fake: rb multiplier
    const char* k_contract = "rb1705";

    struct model_order_t
    {
        place_order_t::direction_t direction;
        int64_t original;   // 带符号
        double price;
        int64_t filled = 0;
        int64_t canceled = 0;
        int64_t remaining() const { return original - filled - canceled; }
    };

    struct model_t
    {
        std::map<uint64_t, model_order_t> live;
        int64_t long_qty = 0;
        int64_t short_qty = 0;      // 带符号（<= 0）
        double long_margin = 0.0;
        double short_margin = 0.0;
    };

    order_result_t::status_t status_for(const model_order_t& order, bool done)
    {
        if (done) return order.canceled != 0 ? order_result_t::CANCEL : order_result_t::FILLED;
        return order.filled != 0 ? order_result_t::PARTIAL : order_result_t::ACCEPT;
    }

    order_result_t report_for(uint64_t id, const model_order_t& order, bool done)
    {
        order_result_t result;
        result.set_local_id(id);
        result.set_contract(k_contract);
        result.set_status(status_for(order, done));
        result.set_done(done);
        result.set_direction(order.direction);
        result.set_time_condition(place_order_t::GFD);
        result.set_target_px(order.price);
        result.set_target_vo(order.original);
        result.set_price(order.price);
        result.set_avg_filled_px(order.price);
        result.set_filled_volume(order.filled);
        result.set_cancel_volume(order.canceled);
        result.set_remain_volume(order.remaining());
        return result;
    }

    void check(const order_ledger_t& ledger, const model_t& model)
    {
        const auto view = ledger.view(k_contract);
        const auto& pos = view.pos;

        int64_t buying = 0, shorting = 0, selling = 0, covering = 0;
        double buying_value = 0.0, shorting_value = 0.0;
        for (const auto& [id, order] : model.live)
        {
            (void)id;
            const auto rest = order.remaining();
            if (order.direction == place_order_t::OPEN)
            {
                if (order.original > 0) { buying += rest; buying_value += rest * order.price; }
                else { shorting += rest; shorting_value -= rest * order.price; }
            }
            else if (order.original > 0)
            {
                covering += rest;
            }
            else
            {
                selling += rest;
            }
        }

        REQUIRE(pos.buying == buying);
        REQUIRE(pos.shorting == shorting);
        REQUIRE(pos.covering == covering);
        REQUIRE(pos.selling == selling);
        REQUIRE(pos.buying_value == Approx(buying_value).margin(1e-6));
        REQUIRE(pos.shorting_value == Approx(shorting_value).margin(1e-6));
        if (buying == 0) REQUIRE(pos.buying_value == 0.0);

        if (shorting == 0) REQUIRE(pos.shorting_value == 0.0);

        REQUIRE(pos.bought == model.long_qty);
        REQUIRE(pos.shorten == model.short_qty);
        REQUIRE(pos.long_margin_known);
        REQUIRE(pos.short_margin_known);
        REQUIRE(pos.long_margin == Approx(model.long_margin).margin(1e-6));
        REQUIRE(pos.short_margin == Approx(model.short_margin).margin(1e-6));
        if (model.long_qty == 0) REQUIRE(pos.long_margin == 0.0);

        if (model.short_qty == 0) REQUIRE(pos.short_margin == 0.0);

        // 单边大保证金：持仓加在途开仓，多空取大
        const double expected_cost = (model.long_qty == 0 && model.short_qty == 0 && buying == 0 && shorting == 0)
            ? 0.0
            : std::max(model.long_margin + buying_value * k_rate * k_multiplier,
                       model.short_margin + shorting_value * k_rate * k_multiplier);
        REQUIRE(pos.margin_cost == Approx(expected_cost).margin(1e-6));
        REQUIRE(view.total_margin_cost == Approx(pos.margin_cost).margin(1e-6));
    }
}

TEST_CASE("order ledger margin and in-flight bookkeeping stay consistent through random order flows", "[trade][margin][ledger]")
{
    fake::config_t::init_conf();

    for (unsigned seed = 1; seed <= 20; ++seed)
    {
        CAPTURE(seed);
        std::mt19937 rng(seed);
        auto pick = [&](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); };

        order_ledger_t ledger(true, risk_config_t::from_conf());
        model_t model;
        uint64_t next_id = 1;
        check(ledger, model);

        for (int step = 0; step < 400; ++step)
        {
            CAPTURE(step);
            const int op = pick(0, 9);
            if (op <= 2 || model.live.empty())
            {
                // 下单：开多 / 开空 / 平今多 / 平今空（平仓量不超过未被在途平仓占用的持仓）
                const int kind = pick(0, 3);
                model_order_t order{place_order_t::OPEN, 0, static_cast<double>(pick(90, 110))};
                if (kind == 0) order.original = pick(1, 5);
                else if (kind == 1) order.original = -pick(1, 5);
                else
                {
                    int64_t pending_sell = 0, pending_cover = 0;
                    for (const auto& [id, live] : model.live)
                    {
                        (void)id;
                        if (live.direction == place_order_t::CLOSE_TODAY)
                            (live.original < 0 ? pending_sell : pending_cover) += live.remaining();
                    }
                    const int64_t can_sell = model.long_qty + pending_sell;      // pending_sell <= 0
                    const int64_t can_cover = -model.short_qty - pending_cover;
                    if (kind == 2 && can_sell > 0) { order.direction = place_order_t::CLOSE_TODAY; order.original = -pick(1, static_cast<int>(can_sell)); }
                    else if (kind == 3 && can_cover > 0) { order.direction = place_order_t::CLOSE_TODAY; order.original = pick(1, static_cast<int>(can_cover)); }
                    else continue;
                }

                place_order_t place;
                place.set_timestamp(static_cast<uint64_t>(step));
                place.set_contract(k_contract);
                place.set_price(order.price);
                place.set_volume(order.original);
                place.set_direction(order.direction);
                place.set_time_condition(place_order_t::GFD);
                const auto id = next_id++;
                ledger.place(id, decision_t(order.direction), place, report_for(id, order, false));
                model.live.emplace(id, order);
            }
            else
            {
                auto it = model.live.begin();
                std::advance(it, pick(0, static_cast<int>(model.live.size()) - 1));
                const auto id = it->first;
                auto& order = it->second;
                const int64_t sign = order.original > 0 ? 1 : -1;
                const int64_t rest = order.remaining() * sign;

                int64_t fill = 0;
                bool done = false;
                bool sloppy = false;
                if (op <= 6)
                {
                    fill = pick(1, static_cast<int>(rest));
                    done = fill == rest;
                }
                else
                {
                    // 撤单（有时附带最后一笔成交）；三成概率先来一条累计量没填对的终态回报
                    fill = pick(0, 1) ? pick(0, static_cast<int>(rest) - 1) : 0;
                    done = true;
                    sloppy = pick(0, 9) < 3;
                }

                const int64_t delta = fill * sign;
                order.filled += delta;
                order_result_t report;
                if (done && op > 6)
                {
                    order.canceled = order.original - order.filled;
                    report = report_for(id, order, true);
                }
                else
                {
                    report = report_for(id, order, done);
                }

                if (sloppy)
                {
                    // 撤单量没填、剩余量还挂着：拒收，订单和占用都不动
                    auto bad = report;
                    bad.set_cancel_volume(0);
                    bad.set_remain_volume(order.original - order.filled);
                    REQUIRE_FALSE(ledger.apply_report(id, bad).has_value());
                    REQUIRE(ledger.has_order(id));
                    auto before = order;
                    before.filled -= delta;
                    before.canceled = 0;
                    model_t unchanged = model;
                    unchanged.live[id] = before;
                    check(ledger, unchanged);
                }

                const auto applied = ledger.apply_report(id, report);
                REQUIRE(applied.has_value());
                REQUIRE(applied->filled_volume() == order.filled);
                if (done)
                {
                    REQUIRE(applied->remain_volume() == 0);
                    REQUIRE(applied->filled_volume() + applied->cancel_volume() == order.original);
                }

                // 模型：开仓按委托价累计保证金；平仓按比例释放（均价不变）
                if (delta != 0)
                {
                    const double add = std::abs(static_cast<double>(delta)) * order.price * k_rate * k_multiplier;
                    if (order.direction == place_order_t::OPEN)
                    {
                        if (delta > 0) { model.long_qty += delta; model.long_margin += add; }
                        else { model.short_qty += delta; model.short_margin += add; }
                    }
                    else if (delta < 0)
                    {
                        const auto before = model.long_qty;
                        model.long_qty += delta;
                        model.long_margin = model.long_qty == 0 ? 0.0 : model.long_margin * model.long_qty / before;
                    }
                    else
                    {
                        const auto before = model.short_qty;
                        model.short_qty += delta;
                        model.short_margin = model.short_qty == 0 ? 0.0 : model.short_margin * model.short_qty / before;
                    }
                }

                if (done)
                {
                    ledger.remove_order(id);
                    model.live.erase(id);
                }
            }
            check(ledger, model);
        }
    }
}
