/*
 * 2026 Hvate
 * All rights reserved.
 *
 * demo_regression_construct — regression_t 构造冒烟（不跑 Md）。
 *
 * 加载 strategy_info.conf / signals.conf，经 Ts + Ss 构造 regression_t，
 * 打印合约、盈亏、参数与风控；不调用 start()、不 replay tick。
 * 对应单测 regression_smoke_test "[regression][smoke]" 的可执行版入门。
 */

#include "demo_common.hpp"

#include <ploutus/backtest/exchange/td_rander_t.h>
#include <ploutus/trade/server/trade_server_t.h>
#include <ploutus/backtest/exchange/md_replayer_t.h>
#include <ploutus/signal/signal_server_t.h>
#include <ploutus/pricer/strategy/regression_t.h>
#include <ploutus/runtime/engine_t.h>

using namespace ploutus;
using namespace ploutus::examples;
using ploutus::exchange::td_rander_t;
using ploutus::trade::trade_server_t;
using ploutus::signal::signal_server_t;
using ploutus::exchange::md_replayer_t;
using ploutus::pricer::strategy::regression_t;
using ploutus::runtime::engine_t;

int main(int argc, char** argv)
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
    // 各组件登记到 engine，main 返回前按依赖顺序关停（提前 return 时由析构兜底）
    engine_t engine;
    auto td = engine.add(engine_t::role_t::td, std::make_shared<td_rander_t>(seed, pass_rate), "td_rander");
    auto md = engine.add(engine_t::role_t::md, std::make_shared<md_replayer_t>(files), "md_replayer");
    auto ss = engine.add(engine_t::role_t::signal, signal_server_t::new_signal_server(md, false), "ss");
    auto ts = engine.add(engine_t::role_t::trade, trade_server_t::new_trade_server(td), "ts");
    auto strat = engine.add(engine_t::role_t::strategy,
                            regression_t::new_strategy(strategy_name(), trading_day(), ts, ss), strategy_name());

    std::cout << "--- construct ok ---\n";
    std::cout << "trade contract : " << strat->get_trade_contract() << "\n";
    std::cout << "initial pnl    : " << strat->get_pnl() << "\n";
    std::cout << "stopped        : " << (strat->is_stop() ? "yes" : "no") << "\n";

    strat->show_param();
    strat->show_risk();

    std::cout << "--- note ---\n";
    std::cout << "No Md replay; for full pipeline see demo_historical_tick_replay or demo_strategy_dry_run.\n";

    engine.shutdown();
    return 0;
}
