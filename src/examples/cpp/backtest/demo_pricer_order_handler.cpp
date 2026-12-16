/*
 * 2026 Hvate
 * All rights reserved.
 *
 * demo_pricer_order_handler — order_handler_t 本地 SUB_SYM + 短回放 + 报单（无 CTP）。
 *
 * MdReplayer -> Ss -> order_handler_t（is_local 订阅）-> Ts -> TdRander。
 * 回放若干 tick 后演示 gfd_limit_order；展示 order_handler 与 Ss 订阅链，
 * 不挂载完整 regression_t 逻辑。
 */

#include "demo_common.hpp"

#include <ploutus/backtest/exchange/td_rander_t.h>
#include <ploutus/trade/server/trade_server_t.h>
#include <ploutus/signal/signal_server_t.h>
#include <ploutus/backtest/exchange/md_replayer_t.h>
#include <ploutus/pricer/strategy/order_handler_t.h>
#include <ploutus/runtime/engine_t.h>

using namespace ploutus;
using namespace ploutus::examples;
using ploutus::exchange::td_rander_t;
using ploutus::trade::trade_server_t;
using ploutus::signal::signal_server_t;
using ploutus::exchange::md_replayer_t;
using ploutus::pricer::strategy::order_handler_t;
using ploutus::runtime::engine_t;

namespace
{
    size_t replay_max_ticks()
    {
        return static_cast<size_t>(std::atol(getenv_or("PLOUTUS_REPLAY_MAX_TICKS", "50").c_str()));
    }

} // namespace

int main(int argc, char** argv)
{
    (void)argc;
    (void)argv;

    init_logging();
    print_banner("C++ demo: order_handler + local SUB_SYM");

    const auto tick_file = tick_replay_file();
    const auto max_ticks = replay_max_ticks();
    std::cout << "tick file    : " << tick_file << "\n";
    std::cout << "max ticks    : " << max_ticks << "\n";

    if (!boost::filesystem::exists(boost::filesystem::path(tick_file)))
    {
        std::cerr << "Missing tick replay file. Generate sample data:\n"
                  << "  bash scripts/run-ploutus.sh python2 src/examples/python/backtest/generate_replay_sample.py\n";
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

    auto handler = std::make_shared<order_handler_t>(strategy_name(), ts, ss);
    handler->subscribe();
    std::cout << "order_handler subscribed (local SUB_SYM via Ss)\n";

    const size_t ticks = md->run(max_ticks);
    std::cout << "ticks replayed : " << ticks << "\n";

    const uint64_t order_ts = 946684800000000000ULL; // 占位时间戳（2000-01-01 的纳秒数）
    handler->gfd_limit_order(order_ts, 1, 3200.0);
    std::cout << "gfd_limit_order vol=1 price=3200.0\n";
    std::cout << "has_bid        : " << (handler->has_bid() ? "yes" : "no") << "\n";
    std::cout << "theo position  : " << handler->get_position().theo_position << "\n";

    // order_handler 不是 lifecycle 组件：先自己停单，再让 engine 关停其余组件
    handler->shutdown();
    engine.shutdown();
    return 0;
}
