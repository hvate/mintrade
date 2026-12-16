/*
 * 2026 Hvate
 * All rights reserved.
 *
 * demo_live_trading_system — 示例 3：仿实盘的交易循环（实盘交易系统骨架）。
 *
 * 端到端链路（回放在主线程上驱动 Ss，策略像实盘一样跑在自己的事件线程上，Ts 在自己的工作线程上处理订单）：
 *   行情 -> Ss -> Ts -> regression 策略
 *   -> 持仓监控 + 盈亏。
 *
 * 行情：MdReplayer 读 *.new tick 流水，代替实盘柜台的 Md 适配器（CTP / AMQP / ZMQ）。
 * 真连 CTP Md + Td 用 demo_ctp_live（见 src/examples/cpp/README.md）。Ss / Ts / 策略的接法不变。
 *
 * 仿真 Td：默认 TdRander（随机成交），PLOUTUS_TD_SIM=market 时用 TdMarket（按 tick 价格成交）。
 * 实盘生产用 mkt.Td(...) 连柜台。
 *
 * 配置和 tick 样本与 run_factor_replay.py 相同（rb1705、rb20161111.new）。
 *
 * 策略事件线程：PLOUTUS_STRATEGY_THREAD / PLOUTUS_STRATEGY_WAIT / PLOUTUS_STRATEGY_CPU，
 * 见 demo_common.hpp 的 strategy_engine_from_env（0 = 在回放 / Ts 线程上直接处理）。
 * 告警：总会写日志；设了 PLOUTUS_ALERT_FILE 时另外追加到 JSONL 文件（install_alert_file_from_env）。
 *
 * 关停：每个组件都登记到 runtime::engine_t；main 返回前 engine.shutdown()
 * 按依赖顺序停掉它们并 join Ts 工作线程（见 src/core/runtime/engine_t.h）。
 */

#include "demo_common.hpp"

#include <ploutus/backtest/exchange/md_replayer_t.h>
#include <ploutus/backtest/exchange/td_market_t.h>
#include <ploutus/backtest/exchange/td_rander_t.h>
#include <ploutus/pricer/strategy/regression_t.h>
#include <ploutus/runtime/engine_t.h>
#include <ploutus/signal/signal_server_t.h>
#include <ploutus/trade/server/trade_server_t.h>

#include <iomanip>

using namespace ploutus;
using namespace ploutus::examples;
using ploutus::exchange::md_replayer_t;
using ploutus::exchange::td_market_t;
using ploutus::exchange::td_rander_t;
using ploutus::pricer::strategy::regression_t;
using ploutus::runtime::engine_t;
using ploutus::signal::signal_server_t;
using ploutus::trade::trade_server_t;
using ploutus::i::sender_i;

namespace
{
    std::string td_sim_mode()
    {
        return getenv_or("PLOUTUS_TD_SIM", "rander");
    }

    void print_signal_summary(const std::shared_ptr<regression_t>& strat)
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

int main(int argc, char** argv)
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
                  << "  bash scripts/run-ploutus.sh python2 src/examples/python/backtest/generate_replay_sample.py\n"
                  << "  # CONTRACT rb1705 -> replayed_futures/rb20161111.new\n";
        return 1;
    }

    load_backtest_configs();

    const double pass_rate = std::atof(getenv_or("PLOUTUS_TD_PASS_RATE", "1.0").c_str());
    const unsigned seed = static_cast<unsigned>(std::atol(getenv_or("PLOUTUS_TD_SEED", "0").c_str()));
    const double slippage = std::atof(getenv_or("PLOUTUS_SLIPPAGE", "0.0").c_str());

    // 先于各组件声明：提前 return 时它最后析构，析构里也会 shutdown
    engine_t engine;

    std::vector<boost::filesystem::path> files{boost::filesystem::path(tick_file)};
    auto md = engine.add(engine_t::role_t::md, std::make_shared<md_replayer_t>(files), "md_replayer");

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
    engine.add(engine_t::role_t::td, td, td_mode);
    install_alert_file_from_env();

    // Ss 用单线程（multithread=false），与 run_factor_replay.py 相同，避免回放时的竞争
    auto ss = engine.add(engine_t::role_t::signal, signal_server_t::new_signal_server(md, false), "ss");
    auto ts = engine.add(engine_t::role_t::trade, trade_server_t::new_trade_server(td), "ts");
    auto strat = engine.add(engine_t::role_t::strategy,
        regression_t::new_strategy(strategy_name(), trading_day(), ts, ss, strategy_engine_from_env(0)), strategy_name());

    std::cout << "\n--- pipeline ---\n";
    std::cout << "1. Signal Server (Ss)  : factors from signals.conf\n";
    std::cout << "2. Trade Server (Ts)   : orders / fills via simulation Td\n";
    std::cout << "3. regression strategy : " << strategy_name() << "\n";
    std::cout << "4. Position / PnL      : order_handler + losswin (if enabled)\n";
    std::cout << "trade contract : " << strat->get_trade_contract() << "\n\n";

    std::cout << "--- run (strat.start + md.run) ---\n";
    strat->start();
    const size_t ticks = md->run(0);
    // 回放推完时策略线程和 Ts 线程之间可能还有往返中的单和回报：轮流排空，直到策略队列不再有新事件，汇总才完整
    const auto strategy_engine = strat->engine();
    for (uint64_t seen = ~uint64_t(0); strategy_engine && seen != strategy_engine->published();)
    {
        seen = strategy_engine->published();
        strategy_engine->wait_idle(std::chrono::seconds(10));
        ts->wait_idle();
    }
    ts->wait_idle();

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

    // 策略 → 行情 → Ss → Ts（join 工作线程）→ Td；之后进程退出时没有后台线程在跑
    engine.shutdown();
    return 0;
}
