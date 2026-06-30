/*
 * 2026 Hvate
 * All rights reserved.
 *
 * Demo 3 — live-style trading loop (实盘交易系统骨架).
 *
 * End-to-end pipeline on a single thread:
 *   Market data -> Signal Server (Ss) -> Trade Server (Ts) -> regression strategy
 *   -> position monitor + PnL.
 *
 * Market data: MdReplayer on *.new tick journal stands in for a live exchange Md
 * adapter (CTP / AMQP / ZMQ). For real CTP Md+Td use demo_live_ctp (see README).
 * Ss / Ts / Strategy wiring stays the same.
 *
 * Simulation Td: TdRander (random fill) by default, or TdMarket (tick-priced fills)
 * via PLOUTUS_TD_SIM=market. Live production uses mkt.Td(...) to the broker.
 *
 * Same conf and tick sample as run_factor_replay.py (rb1705, rb20161111.new).
 */

#include "demo_common.hpp"

#include <ploutus/exchange/md_replayer_t.h>
#include <ploutus/exchange/td_market_t.h>
#include <ploutus/exchange/td_rander_t.h>
#include <ploutus/pricer/strategy/regression_t.h>
#include <ploutus/signal/signal_server_t.h>
#include <ploutus/trade/trade_server_t.h>

#include <iomanip>

using namespace ploutus;
using namespace ploutus::examples;
using ploutus::exchange::md_replayer_t;
using ploutus::exchange::td_market_t;
using ploutus::exchange::td_rander_t;
using ploutus::pricer::strategy::regression_t;
using ploutus::signal::signal_server_t;
using ploutus::trade::trade_server_t;
using ploutus::i::sender_i;

namespace
{
    std::string td_sim_mode()
    {
        return getenv_or("PLOUTUS_TD_SIM", "rander");
    }

    void print_signal_summary(const std::shared_ptr<regression_t> & strat)
    {
        const double pos = strat->get_pos_signal();
        const double neg = strat->get_neg_signal();
        std::cout << "pos_signal     : ";
        if (std::isnan(pos))
        {
            std::cout << "n/a (strategy pricer_type may not expose aggregate signals)\n";
        }
        else
        {
            std::cout << pos << "\n";
        }
        std::cout << "neg_signal     : ";
        if (std::isnan(neg))
        {
            std::cout << "n/a\n";
        }
        else
        {
            std::cout << neg << "\n";
        }
    }

} // namespace

int main(int argc, char ** argv)
{
    (void)argc;
    (void)argv;

    init_logging();
    print_banner("C++ demo: live-style trading system");

    const auto tick_file = tick_replay_file();
    const auto td_mode = td_sim_mode();
    std::cout << "tick file      : " << tick_file << "\n";
    std::cout << "md source      : MdReplayer (swap for live Md adapter in production)\n";
    std::cout << "td simulation  : " << td_mode << "\n";

    if (!boost::filesystem::exists(boost::filesystem::path(tick_file)))
    {
        std::cerr << "Missing tick replay file. Generate sample data:\n"
                  << "  export PLOUTUS_CONFIG_DIR=src/examples/python\n"
                  << "  bash scripts/run-ploutus.sh python2 src/examples/python/generate_replay_sample.py\n"
                  << "  # CONTRACT rb1705 -> replayed_futures/rb20161111.new\n";
        return 1;
    }

    load_backtest_configs();

    const double pass_rate = std::atof(getenv_or("PLOUTUS_TD_PASS_RATE", "1.0").c_str());
    const unsigned seed = static_cast<unsigned>(std::atol(getenv_or("PLOUTUS_TD_SEED", "0").c_str()));
    const double slippage = std::atof(getenv_or("PLOUTUS_SLIPPAGE", "0.0").c_str());

    std::vector<boost::filesystem::path> files{boost::filesystem::path(tick_file)};
    auto md = std::make_shared<md_replayer_t>(files);

    std::shared_ptr<sender_i> td;
    if (td_mode == "market")
    {
        td = std::make_shared<td_market_t>(md, slippage);
        std::cout << "slippage       : " << slippage << " ticks (TdMarket)\n";
    }
    else
    {
        td = std::make_shared<td_rander_t>(seed, pass_rate);
        std::cout << "td pass rate   : " << pass_rate << " (TdRander)\n";
    }

    // Ss multithread=false: same as run_factor_replay.py (avoid replay races).
    auto ss = signal_server_t::new_signal_server(md, false);
    auto ts = trade_server_t::new_trade_server(td);
    auto strat = regression_t::new_strategy(strategy_name(), trading_day(), ts, ss);

    std::cout << "\n--- pipeline ---\n";
    std::cout << "1. Signal Server (Ss)  : factors from signals.conf\n";
    std::cout << "2. Trade Server (Ts)   : orders / fills via simulation Td\n";
    std::cout << "3. regression strategy : " << strategy_name() << "\n";
    std::cout << "4. Position / PnL      : order_handler + losswin (if enabled)\n";
    std::cout << "trade contract : " << strat->get_trade_contract() << "\n\n";

    std::cout << "--- run (strat.start + md.run) ---\n";
    strat->start();
    const size_t ticks = md->run(0);

    std::cout << "\n--- session summary ---\n";
    std::cout << "ticks processed: " << ticks << "\n";
    std::cout << "strategy ticks : " << strat->get_count() << "\n";
    std::cout << "stopped        : " << (strat->is_stop() ? "yes" : "no") << "\n";
    std::cout << "total pnl      : " << std::fixed << std::setprecision(2) << strat->get_pnl() << "\n";
    std::cout << "last update ns : " << strat->get_lastupdate() << "\n";
    print_signal_summary(strat);

    std::cout << "\n--- strategy status ---\n";
    strat->show_status();

    std::cout << "\n--- positions ---\n";
    strat->show_position();

    std::cout << "\n--- pnl detail ---\n";
    strat->show_pnl();

    return 0;
}
