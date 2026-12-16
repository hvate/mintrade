/*
 * 2026 Hvate
 * All rights reserved.
 *
 * demo_bridge_marketdata — 纯 tick 录播 + bridge_marketdata_t + td_pats 仿真撮合，输出盈亏统计。
 *
 * 读取长度前缀 market_data_t（*.new），不经 Ss 预录因子；对应 bridge README §bridge_marketdata_t。
 */

#include "demo_common.hpp"

#include <ploutus/backtest/exchange/td_pats_t.h>
#include <ploutus/backtest/bridge/bridge_marketdata_t.h>

using namespace ploutus;
using namespace ploutus::examples;
using ploutus::exchange::td_pats_t;
using ploutus::bridge::bridge_marketdata_t;

int main(int argc, char** argv)
{
    (void)argc;
    (void)argv;

    init_logging();
    print_banner("C++ demo: bridge_marketdata tick backtest");

    const auto tick_file = tick_replay_file();
    std::cout << "tick file    : " << tick_file << "\n";
    std::cout << "pipeline     : *.new -> bridge_marketdata_t -> td_pats -> regression\n";

    if (!boost::filesystem::exists(boost::filesystem::path(tick_file)))
    {
        std::cerr << "Missing tick replay file. Generate rb sample:\n"
                  << "  bash scripts/run-ploutus.sh python2 src/examples/python/backtest/generate_replay_sample.py\n";
        return 1;
    }

    load_backtest_configs();

    auto td = std::make_shared<td_pats_t>(std::shared_ptr<ploutus::i::sender_i>{});
    bridge_marketdata_t bridge(tick_file, trading_day(), td);
    bridge.add_strategy(strategy_name());

    const uint64_t updates = bridge.run();

    std::cout << "--- result ---\n";
    std::cout << "strategy updates: " << updates << "\n";
    std::cout << "PnL               : " << bridge.get_total_pnl() << "\n";
    std::cout << "filled orders     : " << bridge.get_filled_order() << "\n";
    std::cout << "rejected orders   : " << bridge.get_rejected_order() << "\n";
    std::cout << "filled qty        : " << bridge.get_filled_qty() << "\n";
    std::cout << "cancel qty        : " << bridge.get_cancel_qty() << "\n";
    std::cout << "last update (ns)  : " << bridge.get_lastupdate() << "\n";

    if (bridge.get_lastupdate() == 0)
    {
        std::cerr << "ERROR: no tick data processed; check replay file vs symbol_list.conf\n";
        return 1;
    }
    return 0;
}
