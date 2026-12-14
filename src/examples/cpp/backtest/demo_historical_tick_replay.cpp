/*
 * 2026 Hvate
 * All rights reserved.
 *
 * Demo 1 — historical tick replay backtest (single-pass).
 *
 * MdReplayer (*.new tick journal) -> Signal Server (live factors) -> Trade Server
 * -> regression strategy. Same pipeline as src/examples/python/backtest/run_factor_replay.py.
 *
 * Prerequisite tick file (from repo root):
 *   bash scripts/run-ploutus.sh python2 src/examples/python/backtest/generate_replay_sample.py
 *   # or set PLOUTUS_REPLAY_FILE to your own *.new
 */

#include "demo_common.hpp"

#include <ploutus/trade/server/trade_server_t.h>
#include <ploutus/backtest/exchange/td_rander_t.h>
#include <ploutus/signal/signal_server_t.h>
#include <ploutus/backtest/exchange/md_replayer_t.h>
#include <ploutus/pricer/strategy/regression_t.h>
#include <ploutus/runtime/engine_t.h>

using namespace ploutus;
using namespace ploutus::examples;
using ploutus::trade::trade_server_t;
using ploutus::runtime::engine_t;
using ploutus::exchange::td_rander_t;
using ploutus::exchange::md_replayer_t;
using ploutus::signal::signal_server_t;
using ploutus::pricer::strategy::regression_t;

int main(int argc, char** argv)
{
    (void)argc;
    (void)argv;

    init_logging();
    print_banner("C++ demo: historical tick replay");

    const auto tick_file = tick_replay_file();
    std::cout << "tick file    : " << tick_file << "\n";

    if (!boost::filesystem::exists(boost::filesystem::path(tick_file)))
    {
        std::cerr << "Missing tick replay file. Generate sample data:\n"
                  << "  export PLOUTUS_EXAMPLES_DIR=src/examples\n"
                  << "  bash scripts/run-ploutus.sh python2 src/examples/python/backtest/generate_replay_sample.py\n"
                  << "  # ensure CONTRACT=rb1705 in that script or use run_factor_replay.py once\n";
        return 1;
    }

    load_backtest_configs();

    const double pass_rate = std::atof(getenv_or("PLOUTUS_TD_PASS_RATE", "1.0").c_str());
    const unsigned seed = static_cast<unsigned>(std::atol(getenv_or("PLOUTUS_TD_SEED", "0").c_str()));

    std::vector<boost::filesystem::path> files{boost::filesystem::path(tick_file)};
    // 各组件登记到 engine，main 返回前按依赖顺序关停（提前 return 时由析构兜底）
    engine_t engine;
    auto td = engine.add(engine_t::role_t::td, std::make_shared<td_rander_t>(seed, pass_rate), "td_rander");
    auto md = engine.add(engine_t::role_t::md, std::make_shared<md_replayer_t>(files), "md_replayer");
    auto ss = engine.add(engine_t::role_t::signal, signal_server_t::new_signal_server(md, false), "ss");
    auto ts = engine.add(engine_t::role_t::trade, trade_server_t::new_trade_server(td), "ts");
    auto strat = engine.add(engine_t::role_t::strategy,
                            regression_t::new_strategy(strategy_name(), trading_day(), ts, ss), strategy_name());

    strat->start();
    const size_t ticks = md->run(0);
    // 回放在本线程同步推送，Ts 在自己的线程上处理订单：等它处理完排队的单和回报，汇总才完整
    ts->wait_idle();

    std::cout << "--- result ---\n";
    std::cout << "ticks replayed : " << ticks << "\n";
    std::cout << "stopped        : " << (strat->is_stop() ? "yes" : "no") << "\n";
    strat->show_pnl();
    strat->show_position();

    engine.shutdown();
    return 0;
}
