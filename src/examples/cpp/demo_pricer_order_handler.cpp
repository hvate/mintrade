/*
 * 2026 Hvate
 * All rights reserved.
 *
 * Demo — order_handler_t 本地 SUB_SYM + 短回放 + 报单（无 CTP）。
 *
 * MdReplayer -> Ss -> order_handler_t（is_local 订阅）-> Ts -> TdRander。
 * 回放若干 tick 后演示 gfd_limit_order；展示 order_handler 与 Ss 订阅链，
 * 不挂载完整 regression_t 逻辑。
 */

#include "demo_common.hpp"

#include <ploutus/exchange/td_rander_t.h>
#include <ploutus/trade/trade_server_t.h>
#include <ploutus/signal/signal_server_t.h>
#include <ploutus/exchange/md_replayer_t.h>
#include <ploutus/pricer/strategy/order_handler_t.h>

using namespace ploutus;
using namespace ploutus::examples;
using ploutus::exchange::td_rander_t;
using ploutus::trade::trade_server_t;
using ploutus::signal::signal_server_t;
using ploutus::exchange::md_replayer_t;
using ploutus::pricer::strategy::order_handler_t;

namespace
{
    size_t replay_max_ticks()
    {
        return static_cast<size_t>(std::atol(getenv_or("PLOUTUS_REPLAY_MAX_TICKS", "50").c_str()));
    }

} // namespace

int main(int argc, char ** argv)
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
                  << "  bash scripts/run-ploutus.sh python2 src/examples/python/generate_replay_sample.py\n";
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

    auto handler = std::make_shared<order_handler_t>(strategy_name(), ts, ss);
    handler->subscribe();
    std::cout << "order_handler subscribed (local SUB_SYM via Ss)\n";

    const size_t ticks = md->run(max_ticks);
    std::cout << "ticks replayed : " << ticks << "\n";

    const uint64_t order_ts = 946684800000000000ULL; // placeholder ns
    handler->gfd_limit_order(order_ts, 1, 3200.0);
    std::cout << "gfd_limit_order vol=1 price=3200.0\n";
    std::cout << "has_bid        : " << (handler->has_bid() ? "yes" : "no") << "\n";
    std::cout << "theo position  : " << handler->get_position().theo_position << "\n";

    return 0;
}
