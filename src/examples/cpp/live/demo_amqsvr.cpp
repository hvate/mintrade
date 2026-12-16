/*
 * 2026 Hvate
 * All rights reserved.
 *
 * demo_amqsvr — RabbitMQ 行情服务端（MdReplayer -> amqp::md_server_t）。
 *
 * 上游回放 tick 文件（本示例不连 CTP；生产上用 CTP Md，见 src/examples/python/live/amqsvr.py）。
 * 客户端用 demo_amqmd / amqmd.py 连接。
 *
 * 需要下面的 host / port 上有 RabbitMQ。
 */

#include "demo_common.hpp"
#include <amqp/md_server_t.h>
#include <ploutus/backtest/exchange/md_replayer_t.h>

using namespace ploutus;
using namespace ploutus::examples;
using ploutus::exchange::md_replayer_t;

namespace
{
    std::vector<boost::filesystem::path> replay_files(const std::string& tick_file, int passes)
    {
        const int n = passes > 0 ? passes : 10000;
        std::vector<boost::filesystem::path> files;
        files.reserve(static_cast<size_t>(n));
        const boost::filesystem::path path(tick_file);
        for (int i = 0; i < n; ++i)
        {
            files.push_back(path);
        }
        return files;
    }

} // namespace

int main(int argc, char** argv)
{
    (void)argc;
    (void)argv;

    init_logging();
    print_banner("C++ demo: AMQP market data server (MdReplayer -> RabbitMQ)");

    const auto host = getenv_or("PLOUTUS_AMQP_HOST", "localhost");
    const auto port = static_cast<int>(std::atol(getenv_or("PLOUTUS_AMQP_PORT", "5672").c_str()));
    const auto user = getenv_or("PLOUTUS_AMQP_USER", "guest");
    const auto password = getenv_or("PLOUTUS_AMQP_PASSWORD", "guest");
    const auto tick_file = tick_replay_file();
    const auto instr_path = instrs_file();
    const int replay_passes =
        static_cast<int>(std::atol(getenv_or("PLOUTUS_REPLAY_PASSES", "0").c_str()));
    const int status_interval =
        static_cast<int>(std::atol(getenv_or("PLOUTUS_STATUS_INTERVAL", "60").c_str()));

    std::cout << "amqp host     : " << host << ":" << port << "\n";
    std::cout << "amqp user     : " << user << "\n";
    std::cout << "tick file     : " << tick_file << "\n";
    std::cout << "instrs file   : " << instr_path << "\n";
    std::cout << "replay passes : " << (replay_passes > 0 ? std::to_string(replay_passes) : "10000 (default loop)")
              << "\n";
    std::cout << "md source     : MdReplayer (production: CTP Md, see amqsvr.py)\n";

    if (!boost::filesystem::exists(boost::filesystem::path(tick_file)))
    {
        std::cerr << "Missing tick replay file. Generate sample data:\n"
                  << "  bash scripts/run-ploutus.sh python2 src/examples/python/backtest/generate_replay_sample.py\n";
        return 1;
    }

    if (!boost::filesystem::exists(boost::filesystem::path(instr_path)))
    {
        std::cerr << "Missing instrs file: " << instr_path << "\n"
                  << "Create one (see config/instrs.txt) or set PLOUTUS_INSTRS_FILE.\n";
        return 1;
    }

    const auto instrs = load_instrs(instr_path);
    if (instrs.empty())
    {
        std::cerr << "No instruments in " << instr_path << "\n";
        return 1;
    }

    for (const auto& instr : instrs)
    {
        std::cout << "contract      : " << instr << " (client subscribes via demo_amqmd)\n";
    }

    auto md = std::make_shared<md_replayer_t>(replay_files(tick_file, replay_passes));
    auto server = std::make_unique<amqp::md_server_t>(host, port, user, password, md);

    std::cout << "publishing market data (Ctrl+C to stop)...\n";
    std::cout << "Pair with: build/ploutus/demo_amqmd (or amqmd.py)\n";

    std::thread replay_thread([md] {
        const size_t ticks = md->run(0);
        std::cout << "--- replay pass complete ---\n";
        std::cout << "ticks published : " << ticks << "\n";
    });

    while (true)
    {
        std::this_thread::sleep_for(std::chrono::seconds(status_interval > 0 ? status_interval : 60));
    }

    if (replay_thread.joinable()) replay_thread.join();

    return 0;
}
