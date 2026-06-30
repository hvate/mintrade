/*
 * 2026 Hvate
 * All rights reserved.
 *
 * Demo — place_order 冒烟探针（录播 + Ss + Ts，无 CTP）。
 *
 * MdReplayer -> Ss -> test_place_order_t -> Ts -> TdRander。
 * 从 strategy_info.conf 读 trade_symbol，每 10 个 tick 在 min 价发 IOC 买单；
 * 验证 SUB_SYM / PLC_ORD / ORD_STS 链路与合约元数据解析。
 */

#include "demo_common.hpp"

#include <ploutus/exchange/md_replayer_t.h>
#include <ploutus/exchange/td_rander_t.h>
#include <ploutus/pricer/strategy/test_place_order_t.h>
#include <ploutus/signal/signal_server_t.h>
#include <ploutus/trade/trade_server_t.h>

using namespace ploutus;
using namespace ploutus::examples;
using ploutus::exchange::md_replayer_t;
using ploutus::exchange::td_rander_t;
using ploutus::pricer::strategy::test_place_order_t;
using ploutus::signal::signal_server_t;
using ploutus::trade::trade_server_t;

namespace
{
    size_t replay_max_ticks()
    {
        return static_cast<size_t>(std::atol(getenv_or("PLOUTUS_REPLAY_MAX_TICKS", "100").c_str()));
    }

} // namespace

int main(int argc, char ** argv)
{
    (void)argc;
    (void)argv;

    init_logging();
    print_banner("C++ demo: place_order probe (replay SUB_SYM + IOC)");

    const auto tick_file = tick_replay_file();
    const auto max_ticks = replay_max_ticks();
    const auto strat = strategy_name();
    std::cout << "tick file    : " << tick_file << "\n";
    std::cout << "max ticks    : " << max_ticks << "\n";
    std::cout << "strategy     : " << strat << "\n";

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

    auto probe = test_place_order_t::new_test_place_order(ts, ss);
    probe->init(strat);
    std::cout << "test_place_order_t subscribed (SUB_SYM via Ss)\n";

    const size_t ticks = md->run(max_ticks);
    std::cout << "ticks replayed : " << ticks << "\n";
    std::cout << "orders sent    : about every 10 ticks after initial count\n";

    return 0;
}
