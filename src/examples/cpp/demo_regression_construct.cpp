/*
 * 2026 Hvate
 * All rights reserved.
 *
 * Demo — regression_t 构造 smoke（不跑 Md）。
 *
 * 加载 strategy_info.conf / signals.conf，经 Ts + Ss 构造 regression_t，
 * 打印合约、PnL、参数与风控；不调用 start()、不 replay tick。
 * 对应单测 regression_smoke_test "[regression][smoke]" 的可执行版入门。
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
    print_banner("C++ demo: regression_t construct (smoke)");

    load_backtest_configs();

    const auto tick_file = tick_replay_file();
    std::cout << "tick file (unused): " << tick_file << "\n";

    const double pass_rate = std::atof(getenv_or("PLOUTUS_TD_PASS_RATE", "1.0").c_str());
    const unsigned seed = static_cast<unsigned>(std::atol(getenv_or("PLOUTUS_TD_SEED", "0").c_str()));

    std::vector<boost::filesystem::path> files{boost::filesystem::path(tick_file)};
    auto td = std::make_shared<td_rander_t>(seed, pass_rate);
    auto md = std::make_shared<md_replayer_t>(files);
    auto ss = signal_server_t::new_signal_server(md, false);
    auto ts = trade_server_t::new_trade_server(td);
    auto strat = regression_t::new_strategy(strategy_name(), trading_day(), ts, ss);

    std::cout << "--- construct ok ---\n";
    std::cout << "trade contract : " << strat->get_trade_contract() << "\n";
    std::cout << "initial pnl    : " << strat->get_pnl() << "\n";
    std::cout << "stopped        : " << (strat->is_stop() ? "yes" : "no") << "\n";

    strat->show_param();
    strat->show_risk();

    std::cout << "--- note ---\n";
    std::cout << "No Md replay; for full pipeline see demo_historical_tick_replay or demo_strategy_dry_run.\n";

    return 0;
}
