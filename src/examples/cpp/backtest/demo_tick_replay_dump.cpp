/*
 * 2026 Hvate
 * All rights reserved.
 *
 * demo_tick_replay_dump — tick 流水落盘（不跑策略）。
 *
 * MdReplayer（*.new）-> TickDumper -> replay_dir 下的 FileSysDb。
 * 与 src/examples/python/backtest/replay.py 同一条链路。
 */

#include "demo_common.hpp"
#include <ploutus/tools/tick_dumper_t.h>
#include <ploutus/backtest/exchange/md_replayer_t.h>

using namespace ploutus;
using namespace ploutus::examples;
using ploutus::protobuf::db_t;
using ploutus::pricer::tick_dumper_t;
using ploutus::exchange::md_replayer_t;

int main(int argc, char** argv)
{
    (void)argc;
    (void)argv;

    init_logging();
    print_banner("C++ demo: tick replay dump (TickDumper)");

    const auto tick_file = legacy_tick_replay_file();
    const auto contract = dump_contract();
    const int level = static_cast<int>(std::atol(getenv_or("PLOUTUS_DUMP_LEVEL", "1").c_str()));

    std::cout << "tick file     : " << tick_file << "\n";
    std::cout << "dump contract : " << contract << "\n";
    std::cout << "db root       : " << replay_dir() << "\n";

    if (!boost::filesystem::exists(boost::filesystem::path(tick_file)))
    {
        std::cerr << "Missing tick replay file. Generate or copy sample data:\n"
                  << "  bash scripts/run-ploutus.sh python2 src/examples/python/backtest/generate_replay_sample.py\n"
                  << "  # replay.py default: replayed_futures/20161111.new\n";
        return 1;
    }

    auto db = std::make_shared<db_t>(boost::filesystem::path(replay_dir()));
    std::vector<boost::filesystem::path> files{boost::filesystem::path(tick_file)};
    auto md = std::make_shared<md_replayer_t>(files);
    auto dumper = tick_dumper_t::new_tick_dumper(md, db, contract, level);

    (void)dumper;
    const size_t ticks = md->run(0);

    std::cout << "--- result ---\n";
    std::cout << "ticks replayed : " << ticks << "\n";
    std::cout << "ticks written to db under: " << replay_dir() << "\n";

    return 0;
}
