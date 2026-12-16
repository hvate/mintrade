/*
 * Smoke and fixture-driven tests for pricer::strategy::regression_t.
 */

#include "config_fake.h"
#include "regression_fixture.h"
#include "pricer/strategy/regression_t.h"
#include "strategy/td_fake.h"

#include <ploutus/trade/server/trade_server_t.h>
#include <ploutus/utils/symbol_parser_t.h>
#include <protobuf/order_t.pb.h>

#include <catch.hpp>
#include <atomic>
#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using namespace ploutus::pricer::strategy;
using namespace ploutus::trade;
using namespace ploutus::protobuf;
using namespace ploutus::i;
using namespace regression_test;
using fake::config_t;
using fake_td_t = strategy::fake::td_exchange_t;

namespace
{
    std::shared_ptr<regression_t> make_smoke_strategy(
        const std::shared_ptr<sender_i>& td,
        const std::shared_ptr<regression_ss_fake_t>& ss)
    {
        return regression_t::new_strategy("regression.smoke", "20161111", td, ss);
    }

    void drive_take_tick(regression_t& strategy,
                         regression_ss_fake_t& ss,
                         uint64_t signal_ns,
                         uint64_t md_ns,
                         double signal_value)
    {
        ss.set_signal("rb_bv_DIFF_LINEAR_SHIFT_1s", signal_value, signal_ns);
        ss.set_signal("rb_tv_TYPE_5s", signal_value, signal_ns);
        strategy.recv(msg_t{msg_t::PUB_SIG, nullptr});

        ss.update_md("rb", 3200.0, 3210.0, md_ns);
        strategy.recv(msg_t{msg_t::PUB_MKT, nullptr});
    }

    void drive_bar_interval_tick(regression_t& strategy,
                                 regression_ss_fake_t& ss,
                                 uint64_t signal_ns,
                                 uint64_t md_ns,
                                 double signal_value,
                                 double bid,
                                 double ask)
    {
        ss.set_signal("rb_bv_DIFF_LINEAR_SHIFT_1s", signal_value, signal_ns);
        ss.set_signal("rb_tv_TYPE_5s", signal_value, signal_ns);
        strategy.recv(msg_t{msg_t::PUB_SIG, nullptr});

        ss.update_md("rb", bid, ask, md_ns);
        strategy.recv(msg_t{msg_t::PUB_MKT, nullptr});
    }

    void drive_bar_interval_checkpoint(regression_t& strategy, regression_ss_fake_t& ss)
    {
        const uint64_t sample_start = session_exchange_ns(9, 30, 0);
        for (int i = 0; i < 52; ++i)
        {
            const uint64_t signal_ns = sample_start + static_cast<uint64_t>(i) * 1000000ULL;
            const double signal_value = (i % 2 == 0) ? 100.0 : -50.0;
            drive_bar_interval_tick(strategy, ss, signal_ns, signal_ns + 1000000ULL,
                                    signal_value, 3200.0, 3210.0);
        }

        const uint64_t checkpoint_md = session_exchange_ns(9, 30, 15);
        drive_bar_interval_tick(strategy, ss, checkpoint_md, checkpoint_md + 1000000ULL,
                                120.0, 3230.0, 3240.0);
    }

    void drive_top_checkpoint(regression_t& strategy, regression_ss_fake_t& ss)
    {
        const uint64_t sample_start = session_exchange_ns(9, 30, 0);
        for (int i = 0; i < 252; ++i)
        {
            const uint64_t signal_ns = sample_start + static_cast<uint64_t>(i) * 1000000ULL;
            const double signal_value = (i % 2 == 0) ? 100.0 : -50.0;
            drive_bar_interval_tick(strategy, ss, signal_ns, signal_ns + 1000000ULL,
                                    signal_value, 3200.0, 3210.0);
        }

        const uint64_t open_md = session_exchange_ns(9, 30, 10) + 1000000ULL;
        drive_bar_interval_tick(strategy, ss, open_md, open_md + 1000000ULL,
                                100.0, 3230.0, 3240.0);
    }

    void drive_same_tick(regression_t& strategy,
                         regression_ss_fake_t& ss,
                         uint64_t exchange_ns,
                         double signal_value)
    {
        ss.set_signal("rb_bv_DIFF_LINEAR_SHIFT_1s", signal_value, exchange_ns);
        ss.set_signal("rb_tv_TYPE_5s", signal_value, exchange_ns);
        strategy.recv(msg_t{msg_t::PUB_SIG, nullptr});

        ss.update_md("rb", 3200.0, 3210.0, exchange_ns);
        strategy.recv(msg_t{msg_t::PUB_MKT, nullptr});
    }

} // namespace

TEST_CASE("regression_t smoke construct", "[regression][smoke]")
{
    config_t::init_conf();
    auto td = std::make_shared<fake_td_t>();
    auto ss = std::make_shared<regression_ss_fake_t>();
    auto strategy = make_smoke_strategy(td, ss);

    REQUIRE(strategy != nullptr);
    REQUIRE(strategy->get_trade_contract() == "rb1705");
    REQUIRE(strategy->get_pnl() == Approx(0.0));
    REQUIRE_FALSE(strategy->is_stop());
}

// 未知 pricer_type 必须报错，不能打一条 ERROR 后照常运行（收行情、不下单、没有任何模式逻辑）
TEST_CASE("regression_t rejects an unknown pricer_type", "[regression][smoke]")
{
    config_t::init_conf();
    auto td = std::make_shared<fake_td_t>();
    auto ss = std::make_shared<regression_ss_fake_t>();
    REQUIRE_THROWS_AS(regression_t::new_strategy("regression.unknown_pricer", "20161111", td, ss), const std::runtime_error&);
}

TEST_CASE("regression_t symbol params from conf", "[regression][smoke]")
{
    config_t::init_conf();
    auto td = std::make_shared<fake_td_t>();
    auto ss = std::make_shared<regression_ss_fake_t>();
    auto strategy = make_smoke_strategy(td, ss);

    REQUIRE(ploutus::utils::symbol_parser_t::get_ticksize("rb") == Approx(17.0));
    REQUIRE(ploutus::utils::symbol_parser_t::get_multiplier("rb") == Approx(19.0));
    REQUIRE(strategy->get_trade_contract() == ploutus::utils::symbol_parser_t::get_contract("rb"));
    (void)strategy;
}

TEST_CASE("regression_t start and strong signal can place order", "[regression][smoke]")
{
    config_t::init_conf();
    auto td = std::make_shared<fake_td_t>();
    auto ss = std::make_shared<regression_ss_fake_t>();
    auto strategy = make_smoke_strategy(td, ss);
    strategy->start();

    const uint64_t t_sig = session_exchange_ns(9, 30, 0);
    const uint64_t t_md = t_sig + 1000000000ULL;
    drive_take_tick(*strategy, *ss, t_sig, t_md, 100.0);

    place_order_t place;
    REQUIRE(td->dequeue(place));
    REQUIRE(place.contract() == "rb1705");
    REQUIRE(place.volume() > 0);
}

TEST_CASE("regression_t shutdown ignores market data and places no orders", "[regression][shutdown]")
{
    config_t::init_conf();
    auto td = std::make_shared<fake_td_t>();
    auto ss = std::make_shared<regression_ss_fake_t>();
    auto strategy = make_smoke_strategy(td, ss);
    strategy->start();
    strategy->shutdown();
    strategy->shutdown();

    // 与 "start and strong signal can place order" 同样的强信号，关停后不下单
    const uint64_t t_sig = session_exchange_ns(9, 30, 0);
    drive_take_tick(*strategy, *ss, t_sig, t_sig + 1000000000ULL, 100.0);

    place_order_t place;
    REQUIRE_FALSE(td->dequeue(place));
}

// 卡顿后补发的积压 tick：本地收到时间比交易所时间晚 10 秒
TEST_CASE("regression_t skips trade logic on stale market data", "[regression][stale]")
{
    config_t::init_conf();
    auto td = std::make_shared<fake_td_t>();
    auto ss = std::make_shared<regression_ss_fake_t>();
    const uint64_t t_sig = session_exchange_ns(9, 30, 0);
    const uint64_t t_md = t_sig + 1000000000ULL;
    const uint64_t late = 10ULL * 1000000000ULL;

    // local_ns 为 0 时本地收到时间 = 交易所时间 + 1ms
    auto send_tick = [&](regression_t& strategy, uint64_t signal_ns, uint64_t md_ns, uint64_t local_ns)
    {
        ss->set_signal("rb_bv_DIFF_LINEAR_SHIFT_1s", 100.0, signal_ns);
        ss->set_signal("rb_tv_TYPE_5s", 100.0, signal_ns);
        strategy.recv(msg_t{msg_t::PUB_SIG, nullptr});

        ss->update_md("rb", 3200.0, 3210.0, md_ns, local_ns);
        strategy.recv(msg_t{msg_t::PUB_MKT, nullptr});
    };

    SECTION("max_md_delay_ms set: the stale tick places nothing, the next fresh tick trades")
    {
        auto strategy = regression_t::new_strategy("regression.smoke.stale", "20161111", td, ss);
        strategy->start();

        send_tick(*strategy, t_sig, t_md, t_md + late);
        place_order_t place;
        REQUIRE_FALSE(td->dequeue(place));

        // 积压补完后的下一笔按时到达：恢复交易
        const uint64_t t_md2 = t_md + late;
        send_tick(*strategy, t_md2 - 500000000ULL, t_md2, 0);
        REQUIRE(td->dequeue(place));
        REQUIRE(place.volume() > 0);

        // 跨到下一分钟：走一遍按分钟汇总的路径
        const uint64_t t_md3 = t_md2 + 60ULL * 1000000000ULL;
        send_tick(*strategy, t_md3 - 500000000ULL, t_md3, 0);
    }

    SECTION("max_md_delay_ms not set: a late tick still trades as before")
    {
        auto strategy = make_smoke_strategy(td, ss);
        strategy->start();

        send_tick(*strategy, t_sig, t_md, t_md + late);
        place_order_t place;
        REQUIRE(td->dequeue(place));
    }
}

// 强平时刻 14:57、收盘 15:00：14:57 之后到收盘只平不开，强信号也不能重新开仓
TEST_CASE("regression_t does not reopen after the force flat time", "[regression][force_flat]")
{
    config_t::init_conf();
    auto td = std::make_shared<fake_td_t>();
    auto ss = std::make_shared<regression_ss_fake_t>();
    auto strategy = regression_t::new_strategy("regression.smoke.flat", "20161111", td, ss);
    strategy->start();

    place_order_t place;
    SECTION("14:58 is still close-only")
    {
        const uint64_t t_sig = session_exchange_ns(14, 58, 0);
        drive_take_tick(*strategy, *ss, t_sig, t_sig + 500000000ULL, 100.0);
        REQUIRE_FALSE(td->dequeue(place));
    }

    SECTION("14:50 trades normally")
    {
        const uint64_t t_sig = session_exchange_ns(14, 50, 0);
        drive_take_tick(*strategy, *ss, t_sig, t_sig + 500000000ULL, 100.0);
        REQUIRE(td->dequeue(place));
    }
}

TEST_CASE("regression_t stop cancels pending GFD for NEXT_TICK_MR", "[regression][stop]")
{
    config_t::init_conf();
    auto td = std::make_shared<fake_td_t>();
    auto ss = std::make_shared<regression_ss_fake_t>();
    auto strategy = regression_t::new_strategy("regression.stop.mr", "20161111", td, ss);
    strategy->start();

    const uint64_t t_sig = session_exchange_ns(9, 30, 0);
    const uint64_t t_md = t_sig + 1000000000ULL;
    drive_take_tick(*strategy, *ss, t_sig, t_md, 100.0);

    place_order_t place;
    REQUIRE(td->dequeue(place));
    REQUIRE(place.volume() > 0);

    strategy->stop();

    cancel_order_t cancel;
    REQUIRE(td->dequeue(cancel));
    REQUIRE(cancel.local_id() == 0);  // fake_td first order local_id
    REQUIRE_FALSE(td->dequeue(cancel));
}

TEST_CASE("regression_t stop skips cancel for BAR_INTERVAL", "[regression][stop]")
{
    config_t::init_conf();
    auto td = std::make_shared<fake_td_t>();
    auto ss = std::make_shared<regression_ss_fake_t>();
    auto strategy = regression_t::new_strategy("regression.stop.bar", "20161111", td, ss);
    strategy->start();

    drive_bar_interval_checkpoint(*strategy, *ss);

    place_order_t place;
    REQUIRE(td->dequeue(place));
    REQUIRE(place.volume() > 0);

    strategy->stop();

    cancel_order_t cancel;
    REQUIRE_FALSE(td->dequeue(cancel));
}

TEST_CASE("regression_t stop skips cancel for NEXT_TICK_TOP", "[regression][stop]")
{
    config_t::init_conf();
    auto td = std::make_shared<fake_td_t>();
    auto ss = std::make_shared<regression_ss_fake_t>();
    auto strategy = regression_t::new_strategy("regression.stop.top", "20161111", td, ss);
    strategy->start();

    drive_top_checkpoint(*strategy, *ss);

    place_order_t place;
    REQUIRE(td->dequeue(place));
    REQUIRE(place.volume() > 0);

    strategy->stop();

    cancel_order_t cancel;
    REQUIRE_FALSE(td->dequeue(cancel));
}

TEST_CASE("regression_t SAME_TICK_TAKER places when signal and md share timestamp", "[regression][same_tick]")
{
    config_t::init_conf();
    auto td = std::make_shared<fake_td_t>();
    auto ss = std::make_shared<regression_ss_fake_t>();
    auto strategy = regression_t::new_strategy("regression.same_tick", "20161111", td, ss);
    strategy->start();

    const uint64_t t = session_exchange_ns(9, 30, 0);
    drive_same_tick(*strategy, *ss, t, 100.0);

    place_order_t place;
    REQUIRE(td->dequeue(place));
    REQUIRE(place.contract() == "rb1705");
    REQUIRE(place.volume() > 0);
}

TEST_CASE("regression_t SAME_TICK_TAKER skips when md is after signal", "[regression][same_tick]")
{
    config_t::init_conf();
    auto td = std::make_shared<fake_td_t>();
    auto ss = std::make_shared<regression_ss_fake_t>();
    auto strategy = regression_t::new_strategy("regression.same_tick", "20161111", td, ss);
    strategy->start();

    const uint64_t t_sig = session_exchange_ns(9, 30, 0);
    const uint64_t t_md = t_sig + 1000000000ULL;
    drive_take_tick(*strategy, *ss, t_sig, t_md, 100.0);

    place_order_t place;
    REQUIRE_FALSE(td->dequeue(place));
}

TEST_CASE("regression_t SAME_TICK_TAKER handles filled ORD_STS", "[regression][same_tick]")
{
    config_t::init_conf();
    auto td = std::make_shared<fake_td_t>();
    auto ss = std::make_shared<regression_ss_fake_t>();
    auto strategy = regression_t::new_strategy("regression.same_tick", "20161111", td, ss);
    strategy->start();

    const uint64_t t = session_exchange_ns(9, 30, 5);
    drive_same_tick(*strategy, *ss, t, 100.0);

    place_order_t place;
    REQUIRE(td->dequeue(place));

    td->on_order(0, static_cast<int>(order_result_t::FILLED), place.volume(), true);
    REQUIRE_FALSE(strategy->is_stop());
}

TEST_CASE("regression_t PUB_MKT updates lastupdate and count", "[regression][smoke]")
{
    config_t::init_conf();
    auto td = std::make_shared<fake_td_t>();
    auto ss = std::make_shared<regression_ss_fake_t>();
    auto strategy = make_smoke_strategy(td, ss);
    strategy->start();

    const uint64_t t_sig = session_exchange_ns(9, 30, 0);
    const uint64_t t_md = t_sig + 1000000000ULL;
    drive_take_tick(*strategy, *ss, t_sig, t_md, 100.0);

    REQUIRE(strategy->get_lastupdate() == t_md);
    REQUIRE(strategy->get_count() == 1);

    const uint64_t t_md2 = t_md + 500000000ULL;
    drive_take_tick(*strategy, *ss, t_sig, t_md2, 100.0);
    REQUIRE(strategy->get_lastupdate() == t_md2);
    REQUIRE(strategy->get_count() == 2);
}

TEST_CASE("regression_t trade_server zero max_size rejects order", "[regression][risk]")
{
    config_t::init_conf_zero_risk();
    auto td = std::make_shared<fake_td_t>();
    auto ts = trade_server_t::new_trade_server(td);
    ts->reload_config();

    auto ss = std::make_shared<regression_ss_fake_t>();
    auto strategy = make_smoke_strategy(ts, ss);
    strategy->start();

    const uint64_t t_sig = session_exchange_ns(9, 31, 0);
    const uint64_t t_md = t_sig + 1000000000ULL;
    drive_take_tick(*strategy, *ss, t_sig, t_md, 100.0);

    place_order_t place;
    REQUIRE_FALSE(td->dequeue(place));
}

namespace
{
    // FAST 模式：喂 tick_count 个间隔 1ms 的 tick，after_ticks 在发完 tick 后立即执行（下单还在等 late_exec），
    // 再等 wait_ms 让 FAST 执行线程把到点的单发出，返回发出的所有下单。
    std::vector<place_order_t> run_fast(const std::string& strategy_name,
                                        int tick_count,
                                        int wait_ms,
                                        const std::function<void(regression_t&, regression_ss_fake_t&)>& after_ticks = {})
    {
        config_t::init_conf();
        auto td = std::make_shared<fake_td_t>();
        auto ss = std::make_shared<regression_ss_fake_t>();
        auto strategy = regression_t::new_strategy(strategy_name, "20161111", td, ss);
        strategy->start();

        const uint64_t t = session_exchange_ns(9, 30, 0);
        for (int i = 0; i < tick_count; ++i)
        {
            const uint64_t ts = t + static_cast<uint64_t>(i) * 1000000ULL;
            drive_take_tick(*strategy, *ss, ts, ts, 100.0);
        }

        if (after_ticks) after_ticks(*strategy, *ss);
        std::this_thread::sleep_for(std::chrono::milliseconds(wait_ms));

        std::vector<place_order_t> orders;
        place_order_t place;
        while (td->dequeue(place))
        {
            orders.push_back(place);
        }
        return orders;
    }
} // namespace

// regression.fast: late_exec = 100ms
TEST_CASE("regression_t FAST places only one batch while late_exec is pending", "[regression][fast]")
{
    const auto single = run_fast("regression.fast", 1, 400);
    REQUIRE(!single.empty());
    REQUIRE(run_fast("regression.fast", 2, 400).size() == single.size());
}

TEST_CASE("regression_t FAST drops the order when strategy stops during late_exec", "[regression][fast]")
{
    const auto orders = run_fast("regression.fast", 1, 400,
        [](regression_t& strategy, regression_ss_fake_t&) { strategy.stop(); });
    REQUIRE(orders.empty());
}

TEST_CASE("regression_t FAST drops the pending order when the strategy shuts down during late_exec", "[regression][fast][shutdown]")
{
    const auto started = std::chrono::steady_clock::now();
    std::chrono::steady_clock::duration shutdown_cost{};
    const auto orders = run_fast("regression.fast", 1, 400,
        [&shutdown_cost](regression_t& strategy, regression_ss_fake_t&)
        {
            const auto before = std::chrono::steady_clock::now();
            strategy.shutdown();
            shutdown_cost = std::chrono::steady_clock::now() - before;
        });
    REQUIRE(orders.empty());
    // 不等 late_exec 到点：排着的单直接作废
    REQUIRE(shutdown_cost < std::chrono::milliseconds(100));
    REQUIRE(std::chrono::steady_clock::now() - started >= std::chrono::milliseconds(400));
}

TEST_CASE("regression_t FAST prices from the last delivered tick, not the live md buffer", "[regression][fast]")
{
    const auto baseline = run_fast("regression.fast", 1, 400);
    REQUIRE(!baseline.empty());

    // 线程 sleep 期间行情缓冲区被改写但还没 PUB_MKT 给策略：不应影响价格
    const auto orders = run_fast("regression.fast", 1, 400,
        [](regression_t&, regression_ss_fake_t& ss) { ss.update_md("rb", 3000.0, 3010.0, session_exchange_ns(9, 30, 1)); });
    REQUIRE(orders.size() == baseline.size());
    for (size_t i = 0; i < orders.size(); ++i)
    {
        REQUIRE(orders[i].price() == baseline[i].price());
    }
}

// regression.fast_slow: late_exec = 1.2s，一秒以上的延时照样发单
TEST_CASE("regression_t FAST supports late_exec of one second or more", "[regression][fast]")
{
    REQUIRE(!run_fast("regression.fast_slow", 1, 1600).empty());
}

// 三路线程同时进入策略：本线程推行情/信号（模拟 Ss 行情线程），fake td 在自己的线程里回报成交（模拟 Ts 工作线程），
// 另一个线程反复调用控制与查询接口（模拟控制台 / Python）。用 ThreadSanitizer 构建运行时不应报数据竞争；
// 普通构建下检查 stop() 之后不会被行情线程改回交易状态。
TEST_CASE("regression_t serializes market data, order reports and control calls", "[regression][concurrency]")
{
    config_t::init_conf();
    auto td = std::make_shared<fake_td_t>();
    auto ss = std::make_shared<regression_ss_fake_t>();
    auto strategy = regression_t::new_strategy("regression.smoke", "20161111", td, ss);
    strategy->start();

    std::atomic<bool> running{true};
    std::thread control([&]
    {
        while (running)
        {
            strategy->freeze();
            strategy->unfreeze();
            strategy->show_status();
            (void)strategy->get_pnl();
            (void)strategy->get_count();
            (void)strategy->is_stop();
        }
    });

    const uint64_t t0 = session_exchange_ns(9, 30, 0);
    for (int i = 0; i < 300; ++i)
    {
        const uint64_t ts = t0 + static_cast<uint64_t>(i) * 1000000000ULL;
        drive_take_tick(*strategy, *ss, ts, ts, (i % 2 == 0) ? 100.0 : -100.0);
        place_order_t place;
        while (td->dequeue(place))
        {
        }
    }

    running = false;
    control.join();

    strategy->stop();
    REQUIRE(strategy->is_stop());
    for (int i = 300; i < 320; ++i)
    {
        const uint64_t ts = t0 + static_cast<uint64_t>(i) * 1000000000ULL;
        drive_take_tick(*strategy, *ss, ts, ts, 100.0);
    }
    REQUIRE(strategy->is_stop());
}

namespace
{
    // 盘口固定 3196/3213（测试配置里 rb 一跳 17，价差一跳）；两路因子同值 v 时合成信号为 0.8v 跳。
    struct book_ticks_t
    {
        regression_t& strategy;
        regression_ss_fake_t& ss;
        uint64_t next_ns = session_exchange_ns(9, 30, 0);

        void next(double signal_value)
        {
            const uint64_t t_sig = next_ns;
            next_ns += 1000000000ULL;
            ss.set_signal("rb_bv_DIFF_LINEAR_SHIFT_1s", signal_value, t_sig);
            ss.set_signal("rb_tv_TYPE_5s", signal_value, t_sig);
            strategy.recv(msg_t{msg_t::PUB_SIG, nullptr});
            ss.update_md("rb", 3196.0, 3213.0, t_sig + 500000000ULL);
            strategy.recv(msg_t{msg_t::PUB_MKT, nullptr});
        }
    };

    std::vector<place_order_t> drain_places(fake_td_t& td)
    {
        std::vector<place_order_t> out;
        place_order_t place;
        while (td.dequeue(place))
        {
            out.push_back(place);
        }
        return out;
    }

    std::vector<cancel_order_t> drain_cancels(fake_td_t& td)
    {
        std::vector<cancel_order_t> out;
        cancel_order_t cancel;
        while (td.dequeue(cancel))
        {
            out.push_back(cancel);
        }
        return out;
    }
}

namespace
{
    // 撤单立即确认的 Ts 替身：包在 fake td 外面，ABT_ORD 一发出就回 CANCEL。
    // 被撤的单在策略算下一笔量之前就没了，cap_by_open_orders 看不到它，测的是 prepare_take_order 自己的判断。
    class instant_cancel_ts_t : public sender_i
    {
        public:
            explicit instant_cancel_ts_t(std::shared_ptr<fake_td_t> td) : td_(std::move(td)) {}

            void send(msg_t& msg, std::shared_ptr<receptor_i> receptor) override
            {
                if (msg.type == msg_t::PLC_ORD) open_[next_id_++] = static_cast<const place_order_t*>(msg.buf)->volume();
                td_->send(msg, receptor);
                if (msg.type == msg_t::ABT_ORD)
                {
                    const uint64_t id = static_cast<const cancel_order_t*>(msg.buf)->local_id();
                    const auto it = open_.find(id);
                    if (it != open_.end())
                    {
                        const int64_t volume = it->second;
                        open_.erase(it);
                        td_->on_order(id, order_result_t::CANCEL, 0, volume, 0, true);
                    }
                }
            }

            void filled(uint64_t id)
            {
                open_.erase(id);
            }

        private:
            std::shared_ptr<fake_td_t> td_;
            std::map<uint64_t, int64_t> open_;
            uint64_t next_id_ = 0;
    };
}

// 场景取自实盘 21:22:19–21:22:21：买单刚发出、回报还没到，信号翻空。这张买单要撤得到，
// 也不能因为 theo_position 买卖相抵成 0 就接着发卖单（在途卖单会到 4 手，size 只有 2）。
TEST_CASE("regression_t GFD does not stack orders behind unconfirmed ones", "[regression][gfd]")
{
    config_t::init_conf();
    auto td = std::make_shared<fake_td_t>(false);   // 不自动回 ACCEPT，回报由测试控制
    auto ss = std::make_shared<regression_ss_fake_t>();
    auto strategy = regression_t::new_strategy("regression.gfd.size2", "20161111", td, ss);
    strategy->start();
    book_ticks_t ticks{*strategy, *ss};

    ticks.next(10.0);
    auto places = drain_places(*td);
    REQUIRE(places.size() == 1);
    REQUIRE(places[0].volume() == 2);

    ticks.next(-10.0);
    places = drain_places(*td);
    REQUIRE(places.size() == 1);
    REQUIRE(places[0].volume() == -2);
    REQUIRE(drain_cancels(*td).empty());   // 买单还没有单号

    ticks.next(-10.0);
    REQUIRE(drain_places(*td).empty());   // 已有 2 手卖单在途，再卖就超过 size

    td->on_order(0, order_result_t::ACCEPT, 0, 0, 3196.0, false);
    auto cancels = drain_cancels(*td);
    REQUIRE(cancels.size() == 1);         // 买单一确认就补撤
    REQUIRE(cancels[0].local_id() == 0);

    td->on_order(1, order_result_t::ACCEPT, 0, 0, 3213.0, false);
    REQUIRE(drain_cancels(*td).empty());  // 卖单是撤单之后发的，留着

    td->on_order(0, order_result_t::CANCEL, 0, 2, 0, true);
    ticks.next(-10.0);
    REQUIRE(drain_places(*td).empty());
    REQUIRE(drain_cancels(*td).empty());
}

// 场景取自实盘 21:26:15：持空 2 手、反手的买 4 手挂着，来一个弱卖信号：只撤掉买单，不能再买 2 手。
// 实盘里这笔还会被 cap_by_open_orders 拦下（撤单在途），这里让撤单立即确认，单测判断本身。多头方向对称。
TEST_CASE("regression_t weak opposite signal only pulls the pending reversal", "[regression][gfd]")
{
    config_t::init_conf();
    auto td = std::make_shared<fake_td_t>(false);
    auto ts = std::make_shared<instant_cancel_ts_t>(td);
    auto ss = std::make_shared<regression_ss_fake_t>();
    auto strategy = regression_t::new_strategy("regression.gfd.size2", "20161111", ts, ss);
    strategy->start();
    book_ticks_t ticks{*strategy, *ss};

    const auto run = [&](double side)
    {
        const double own_px = side < 0 ? 3213.0 : 3196.0;
        const double reverse_px = side < 0 ? 3196.0 : 3213.0;

        ticks.next(10.0 * side);
        auto places = drain_places(*td);
        REQUIRE(places.size() == 1);
        REQUIRE(places[0].volume() == static_cast<int64_t>(2 * side));
        td->on_order(0, order_result_t::ACCEPT, 0, 0, own_px, false);
        td->on_order(0, order_result_t::FILLED, static_cast<int64_t>(2 * side), 0, own_px, true);
        ts->filled(0);

        ticks.next(-10.0 * side);                // 强反向信号：反手 4 手
        places = drain_places(*td);
        REQUIRE(places.size() == 1);
        REQUIRE(places[0].volume() == static_cast<int64_t>(-4 * side));
        td->on_order(1, order_result_t::ACCEPT, 0, 0, reverse_px, false);

        ticks.next(0.75 * side);                 // 合成 0.6 跳：过 low_take、不到 take，偏向原持仓方向
        REQUIRE(drain_places(*td).empty());
        auto cancels = drain_cancels(*td);
        REQUIRE(cancels.size() == 1);
        REQUIRE(cancels[0].local_id() == 1);
    };

    SECTION("holding short")
    {
        run(-1.0);
    }

    SECTION("holding long")
    {
        run(1.0);
    }
}
