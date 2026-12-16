/*
 * 2026 Hvate
 * All rights reserved.
 *
 * demo_dump_market_update — 录制 market_update（tick + 因子），供 bridge 回测用。
 *
 * MdReplayer -> Ss（单线程）-> SignalDumper -> *.market_update
 * 与 src/examples/python/backtest/dump_market_update.py 同一条链路。
 */

#include "demo_common.hpp"

#include <ploutus/backtest/exchange/md_replayer_t.h>
#include <ploutus/pricer/strategy/signal_dumper_t.h>
#include <ploutus/signal/signal_server_t.h>

using namespace ploutus;
using namespace ploutus::examples;
using ploutus::exchange::md_replayer_t;
using ploutus::pricer::strategy::signal_dumper_t;
using ploutus::signal::signal_server_t;

int main(int argc, char** argv)
{
    (void)argc;
    (void)argv;

    init_logging();
    print_banner("C++ demo: dump market_update");

    const auto tick_file = tick_replay_file();
    const auto update_file = market_update_file();

    std::cout << "tick input  : " << tick_file << "\n";
    std::cout << "update out  : " << update_file << "\n";

    if (!boost::filesystem::exists(boost::filesystem::path(tick_file)))
    {
        std::cerr << "Missing tick replay file. Generate rb sample:\n"
                  << "  bash scripts/run-ploutus.sh python2 src/examples/python/backtest/generate_replay_sample.py\n";
        return 1;
    }

    load_backtest_configs();

    if (boost::filesystem::exists(boost::filesystem::path(update_file))) std::remove(update_file.c_str());

    std::vector<boost::filesystem::path> files{boost::filesystem::path(tick_file)};
    auto md = std::make_shared<md_replayer_t>(files);
    auto ss = signal_server_t::new_signal_server(md, false);
    auto dumper = signal_dumper_t::new_signal_dumper(
        ss, session_start(), session_end(), update_file);
    dumper->run();

    const size_t ticks = md->run(0);
    dumper->print_stat();

    std::uintmax_t size = 0;
    if (boost::filesystem::exists(boost::filesystem::path(update_file))) size = boost::filesystem::file_size(boost::filesystem::path(update_file));

    std::cout << "Replay ticks processed: " << ticks << "\n";
    std::cout << "market_update bytes: " << size << "\n";

    if (size == 0)
    {
        std::cerr << "ERROR: no market_update written; check contract vs symbol_list.conf\n";
        return 1;
    }

    std::cout << "Done. Run: build/ploutus/demo_market_update_backtest\n";
    return 0;
}
