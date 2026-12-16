/*
 * 2026 Hvate
 * All rights reserved.
 *
 * demo_historical_tick_replay — 示例 1：历史 tick 回放回测（单遍）。
 *
 * MdReplayer（*.new tick 流水）-> Ss（实时算因子）-> Ts
 * -> regression 策略。与 src/examples/python/backtest/run_factor_replay.py 同一条链路。
 * 柜台是 td_rander：订阅交易合约的行情，按买一卖一撮合，不穿价的 GFD 挂着等行情走到（止盈单挂在涨跌停价上不会成交）。
 * 每推一个 tick 等 Ts 处理完，策略因这个 tick 发的单在下一个 tick 之前到柜台。
 *
 * 先准备 tick 文件（在仓库根目录执行）：
 *   bash scripts/run-ploutus.sh python2 src/examples/python/backtest/generate_replay_sample.py
 *   # 或者把 PLOUTUS_REPLAY_FILE 指向自己的 *.new
 */

#include "demo_common.hpp"

#include <ploutus/trade/server/trade_server_t.h>
#include <ploutus/backtest/exchange/td_rander_t.h>
#include <ploutus/signal/signal_server_t.h>
#include <ploutus/backtest/exchange/md_replayer_t.h>
#include <ploutus/pricer/strategy/regression_t.h>
#include <ploutus/runtime/engine_t.h>
#include <ploutus/utils/strategy_parser_t.h>
#include <ploutus/utils/symbol_parser_t.h>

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
    // td 先于 Ss 订阅：同一个 tick 先更新柜台盘口，策略因这个 tick 发的单按这个 tick 的盘口撮合
    const auto contract = ploutus::utils::symbol_parser_t::get_contract(ploutus::utils::strategy_parser_t::get_string_param(strategy_name(), "trade_symbol"));
    td->watch_market(md, contract);
    auto ss = engine.add(engine_t::role_t::signal, signal_server_t::new_signal_server(md, false), "ss");
    auto ts = engine.add(engine_t::role_t::trade, trade_server_t::new_trade_server(td), "ts");
    auto strat = engine.add(engine_t::role_t::strategy,
                            regression_t::new_strategy(strategy_name(), trading_day(), ts, ss), strategy_name());

    strat->start();
    // 回放在本线程同步推送，Ts 在自己的线程上处理订单：每个 tick 之后等它处理完排队的单和回报，
    // 下一个 tick 才推给柜台撮合，汇总也才完整
    size_t ticks = 0;
    while (md->run(1) > 0)
    {
        ++ticks;
        ts->wait_idle();
    }

    std::cout << "--- result ---\n";
    std::cout << "ticks replayed : " << ticks << "\n";
    std::cout << "stopped        : " << (strat->is_stop() ? "yes" : "no") << "\n";
    strat->show_pnl();
    strat->show_position();

    engine.shutdown();
    return 0;
}
