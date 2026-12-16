/*
 * 2026 Hvate
 * All rights reserved.
 *
 * demo_model_dumper — model_dumper_t 按 strategy_info.conf 模型落盘 signal_update 快照。
 *
 * MdReplayer -> Ss(multi_thread=false) -> model_dumper_t -> *.model_dump
 * 对应 pricer/strategy README 中 model_dumper_t；录播输入同 demo_dump_market_update。
 */

#include "demo_common.hpp"

#include <ploutus/signal/signal_server_t.h>
#include <ploutus/backtest/exchange/md_replayer_t.h>
#include <ploutus/pricer/strategy/model_dumper_t.h>

using namespace ploutus;
using namespace ploutus::examples;
using ploutus::signal::signal_server_t;
using ploutus::exchange::md_replayer_t;
using ploutus::pricer::strategy::model_dumper_t;

namespace
{
    std::string model_dump_file()
    {
        const auto custom = getenv_or("PLOUTUS_MODEL_DUMP_FILE", "");
        if (!custom.empty()) return custom;
        return replay_dir() + "/" + trading_day() + ".model_dump";
    }

} // namespace

int main(int argc, char** argv)
{
    (void)argc;
    (void)argv;

    init_logging();
    print_banner("C++ demo: model_dumper");

    const auto tick_file = tick_replay_file();
    const auto dump_file = model_dump_file();

    std::cout << "tick input  : " << tick_file << "\n";
    std::cout << "model out   : " << dump_file << "\n";

    if (!boost::filesystem::exists(boost::filesystem::path(tick_file)))
    {
        std::cerr << "Missing tick replay file. Generate rb sample:\n"
                  << "  ./build/ploutus/demo_generate_replay_sample\n";
        return 1;
    }

    load_model_dumper_configs();

    if (boost::filesystem::exists(boost::filesystem::path(dump_file))) std::remove(dump_file.c_str());

    std::vector<boost::filesystem::path> files{boost::filesystem::path(tick_file)};
    auto md = std::make_shared<md_replayer_t>(files);
    auto ss = signal_server_t::new_signal_server(md, false);
    auto dumper = model_dumper_t::new_model_dumper(ss, dump_file);
    dumper->run();

    const size_t ticks = md->run(0);

    std::uintmax_t size = 0;
    if (boost::filesystem::exists(boost::filesystem::path(dump_file))) size = boost::filesystem::file_size(boost::filesystem::path(dump_file));

    std::cout << "--- result ---\n";
    std::cout << "Replay ticks processed: " << ticks << "\n";
    std::cout << "model_dump bytes      : " << size << "\n";

    if (size == 0)
    {
        std::cerr << "ERROR: no model_dump written; check strategy_info.conf vs replay contract\n";
        return 1;
    }

    return 0;
}
