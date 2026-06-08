/*
 * 2026 Hvate
 * All rights reserved.
 *
 * Demo 1 — historical tick replay backtest (single-pass).
 *
 * MdReplayer (*.new tick journal) -> Signal Server (live factors) -> Trade Server
 * -> regression strategy. Same pipeline as src/examples/python/run_factor_replay.py.
 *
 * Prerequisite tick file (from repo root):
 *   bash scripts/run-ploutus.sh python2 src/examples/python/generate_replay_sample.py
 *   # or set PLOUTUS_REPLAY_FILE to your own *.new
 */

#include "demo_common.hpp"

#include <ploutus/exchange/md_replayer_t.h>
#include <ploutus/exchange/td_rander_t.h>
#include <ploutus/pricer/strategy/regression_t.h>
#include <ploutus/signal/signal_server_t.h>
#include <ploutus/trade/trade_server_t.h>



using namespace ploutus;
using namespace ploutus::examples;
using ploutus::exchange::md_replayer_t;
using ploutus::exchange::td_rander_t;
using ploutus::pricer::strategy::regression_t;
using ploutus::signal::signal_server_t;
using ploutus::trade::trade_server_t;

int main(int argc, char ** argv)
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
                  << "  bash scripts/run-ploutus.sh python2 src/examples/python/generate_replay_sample.py\n"
                  << "  # ensure CONTRACT=rb1705 in that script or use run_factor_replay.py once\n";
        return 1;
    }

    load_backtest_configs();

    const double pass_rate = std::atof(getenv_or("PLOUTUS_TD_PASS_RATE", "1.0").c_str());
    const unsigned seed = static_cast<unsigned>(std::atol(getenv_or("PLOUTUS_TD_SEED", "0").c_str()));

    std::vector<boost::filesystem::path> files{boost::filesystem::path(tick_file)};
    auto td = std::make_shared<td_rander_t>(seed, pass_rate);
    auto md = std::make_shared<md_replayer_t>(files);
    auto ss = signal_server_t::new_signal_server(md, false);
    auto ts = trade_server_t::new_trade_server(td);
    auto strat = regression_t::new_strategy(strategy_name(), trading_day(), ts, ss);

    strat->start();
    const size_t ticks = md->run(0);

    std::cout << "--- result ---\n";
    std::cout << "ticks replayed : " << ticks << "\n";
    std::cout << "stopped        : " << (strat->is_stop() ? "yes" : "no") << "\n";
    strat->show_pnl();
    strat->show_position();

    return 0;
}
