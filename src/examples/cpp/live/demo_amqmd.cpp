/*
 * 2026 Hvate
 * All rights reserved.
 *
 * demo_amqmd — RabbitMQ 行情客户端（AmqMd -> TickDumper）。
 *
 * AmqpMd（amqp::md_exchange_t）-> TickDumper -> FileSysDb。
 * 与 src/examples/python/live/amqmd.py 同一条链路。
 *
 * 前提：localhost:5672 上有 RabbitMQ，并已启动 demo_amqsvr / amqsvr.py（发布端）。
 */

#include "demo_common.hpp"

#include <amqp/md_exchange_t.h>
#include <ploutus/tools/tick_dumper_t.h>

using namespace ploutus;
using namespace ploutus::examples;
using ploutus::pricer::tick_dumper_t;
using ploutus::protobuf::db_t;

int main(int argc, char** argv)
{
    (void)argc;
    (void)argv;

    init_logging();
    print_banner("C++ demo: AMQP market data client (TickDumper)");

    const auto host = getenv_or("PLOUTUS_AMQP_HOST", "localhost");
    const auto port = static_cast<int>(std::atol(getenv_or("PLOUTUS_AMQP_PORT", "5672").c_str()));
    const auto user = getenv_or("PLOUTUS_AMQP_USER", "guest");
    const auto password = getenv_or("PLOUTUS_AMQP_PASSWORD", "guest");
    const auto db_root = getenv_or("PLOUTUS_AMQP_DB", "amq_futures");
    const auto instr_path = instrs_file();
    const int level = static_cast<int>(std::atol(getenv_or("PLOUTUS_DUMP_LEVEL", "1").c_str()));
    const int status_interval =
        static_cast<int>(std::atol(getenv_or("PLOUTUS_STATUS_INTERVAL", "60").c_str()));

    std::cout << "amqp host     : " << host << ":" << port << "\n";
    std::cout << "amqp user     : " << user << "\n";
    std::cout << "db root       : " << db_root << "\n";
    std::cout << "instrs file   : " << instr_path << "\n";
    std::cout << "dump level    : " << level << "\n";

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

    auto db = std::make_shared<db_t>(boost::filesystem::path(db_root));
    auto md = std::make_shared<amqp::md_exchange_t>(host, port, user, password);

    std::vector<std::shared_ptr<tick_dumper_t>> dumpers;
    dumpers.reserve(instrs.size());
    for (const auto& instr : instrs)
    {
        std::cout << "subscribe     : " << instr << " (level " << level << ")\n";
        dumpers.push_back(tick_dumper_t::new_tick_dumper(md, db, instr, level));
    }

    std::cout << "listening for market data (Ctrl+C to stop)...\n";
    std::cout << "Prerequisite: build/ploutus/demo_amqsvr  (or amqsvr.py)\n";

    while (true)
    {
        std::this_thread::sleep_for(std::chrono::seconds(status_interval > 0 ? status_interval : 60));
    }

    return 0;
}
