/*
 * Smoke and fixture-driven tests for pricer::strategy::regression_t.
 */

#include "config_fake.h"
#include "regression_fixture.h"
#include "pricer/strategy/regression_t.h"
#include "strategy/td_fake.h"

#include <ploutus/trade/trade_server_t.h>
#include <ploutus/utils/symbol_parser_t.h>
#include <protobuf/order_t.pb.h>

#include <catch.hpp>
#include <memory>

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
