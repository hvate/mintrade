/*
 * 2026 Hvate
 * All rights reserved.
 *
 * Demo 2 — session / live-recorded market_update backtest (bridge RegressionFast).
 *
 * Reads length-prefixed market_update_t (tick + precomputed signals), drives
 * regression via bridge::regression_fast_t with td_market_t tied to tick prices
 * from MdReplayer. Typical input is recorded from a live or replay session
 * (dump_market_update.py). Same pipeline as src/examples/python/backtest/run_factor_backtest.py.
 *
 * Prerequisite (from repo root):
 *   bash scripts/run-ploutus.sh python2 src/examples/python/backtest/dump_market_update.py
 */

#include "demo_common.hpp"

#include <ploutus/backtest/bridge/regression_fast_t.h>
#include <ploutus/backtest/exchange/md_replayer_t.h>
#include <ploutus/backtest/exchange/td_market_t.h>

using namespace ploutus;
using namespace ploutus::examples;
using ploutus::bridge::regression_fast_t;
using ploutus::exchange::md_replayer_t;
using ploutus::exchange::td_market_t;

int main(int argc, char** argv)
{
    (void)argc;
    (void)argv;

    init_logging();
    print_banner("C++ demo: market_update backtest (recorded session)");

    const auto tick_file = tick_replay_file();
    const auto update_file = market_update_file();
    const double slippage = std::atof(getenv_or("PLOUTUS_SLIPPAGE", "0.0").c_str());

    std::cout << "tick file    : " << tick_file << "\n";
    std::cout << "update file  : " << update_file << "\n";
    std::cout << "slippage     : " << slippage << " ticks\n";

    if (!boost::filesystem::exists(boost::filesystem::path(update_file)))
    {
        std::cerr << "Missing market_update file. Record from tick replay first:\n"
                  << "  bash scripts/run-ploutus.sh python2 src/examples/python/backtest/dump_market_update.py\n";
        return 1;
    }

    if (!boost::filesystem::exists(boost::filesystem::path(tick_file)))
    {
        std::cerr << "Missing tick file for TdMarket price feed: " << tick_file << "\n";
        return 1;
    }

    load_backtest_configs();

    std::vector<boost::filesystem::path> files{boost::filesystem::path(tick_file)};
    auto md = std::make_shared<md_replayer_t>(files);
    auto td = std::make_shared<td_market_t>(md, slippage);

    regression_fast_t backtest(update_file, trading_day(), td);
    const uint64_t updates = backtest.run(strategy_name(), false);
    backtest.check_stat();

    std::cout << "--- result ---\n";
    std::cout << "updates processed : " << updates << "\n";
    std::cout << "PnL               : " << backtest.get_total_pnl() << "\n";
    std::cout << "filled orders     : " << backtest.get_filled_order() << "\n";
    std::cout << "rejected orders   : " << backtest.get_rejected_order() << "\n";
    std::cout << "filled qty        : " << backtest.get_filled_qty() << "\n";
    std::cout << "cancel qty        : " << backtest.get_cancel_qty() << "\n";
    std::cout << "last update (ns)  : " << backtest.get_lastupdate() << "\n";
    std::cout << "slippage          : " << backtest.get_slippage() << "\n";
    std::cout << "pos/neg signal    : " << backtest.get_pos_signal()
              << " / " << backtest.get_neg_signal() << "\n";

    return 0;
}
