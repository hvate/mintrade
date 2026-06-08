/*
 * 2026 Hvate
 * All rights reserved.
 *
 * Demo — RabbitMQ market data server (CTP Md -> amqp::md_server_t).
 *
 * Production equivalent: src/examples/python/amqsvr.py (CTP mode).
 * Replay demo without CTP: build/ploutus/demo_amqsvr (MdReplayer).
 *
 * Build: PLOUTUS_BUILD_CPP_EXAMPLES=ON, PLOUTUS_BUILD_CTP=ON, PLOUTUS_BUILD_AMQP=ON.
 * CTP SDK: src/adapters/ctp/v6.3.15/lib/
 *
 * Config (no credentials in source):
 *   - JSON: export PLOUTUS_CTP_CONFIG=/path/to/ctp_config.json
 *     (see ctp_config.example.json; md_ctp or run.md_exchange)
 *   - Or env: PLOUTUS_CTP_MD_IP, PLOUTUS_CTP_MD_BROKER, PLOUTUS_CTP_MD_USER,
 *     PLOUTUS_CTP_MD_PASSWORD
 *
 * AMQP: PLOUTUS_AMQP_HOST, PLOUTUS_AMQP_PORT, PLOUTUS_AMQP_USER, PLOUTUS_AMQP_PASSWORD
 *
 * Runtime:
 *   export PLOUTUS_CONFIG_DIR=src/examples/python
 *   export LD_LIBRARY_PATH=build/ploutus:src/adapters/ctp/v6.3.15/lib:$LD_LIBRARY_PATH
 *   build/ploutus/demo_amqsvr_ctp
 */

#include "demo_ctp_config.hpp"

#include <boost/filesystem.hpp>
#include <amqp/md_server_t.h>


#include "md_exchange_t.h"


using namespace ploutus;
using namespace ploutus::examples;
using ctp::md_exchange_t;

int main(int argc, char ** argv)
{
    (void)argc;
    (void)argv;

    init_logging();
    print_banner("C++ demo: AMQP market data server (CTP Md -> RabbitMQ)");

    ctp_endpoint_t ctp_md;
    std::string err;
    if (!load_ctp_md_config(ctp_md, err))
    {
        std::cerr << "CTP Md config error: " << err << "\n\n"
                  << "Set PLOUTUS_CTP_CONFIG to a JSON file (see ctp_config.example.json)\n"
                  << "or export PLOUTUS_CTP_MD_IP, PLOUTUS_CTP_MD_BROKER, PLOUTUS_CTP_MD_USER,\n"
                  << "PLOUTUS_CTP_MD_PASSWORD.\n";
        return 1;
    }

    const auto host = getenv_or("PLOUTUS_AMQP_HOST", "localhost");
    const auto port = static_cast<int>(std::atol(getenv_or("PLOUTUS_AMQP_PORT", "5672").c_str()));
    const auto user = getenv_or("PLOUTUS_AMQP_USER", "guest");
    const auto password = getenv_or("PLOUTUS_AMQP_PASSWORD", "guest");
    const auto instr_path = instrs_file();
    const int status_interval =
        static_cast<int>(std::atol(getenv_or("PLOUTUS_STATUS_INTERVAL", "60").c_str()));

    std::cout << "md source     : CTP Md (live)\n";
    print_ctp_md_config_summary(ctp_md);
    const auto config_source = getenv_or("PLOUTUS_CTP_CONFIG", "(environment variables)");
    std::cout << "ctp config from : " << config_source << "\n";
    std::cout << "amqp host     : " << host << ":" << port << "\n";
    std::cout << "amqp user     : " << user << "\n";
    std::cout << "instrs file   : " << instr_path << "\n";

    if (!boost::filesystem::exists(boost::filesystem::path(instr_path)))
    {
        std::cerr << "Missing instrs file: " << instr_path << "\n"
                  << "Create one (see src/examples/python/instrs.txt) or set PLOUTUS_INSTRS_FILE.\n";
        return 1;
    }

    const auto instrs = load_instrs(instr_path);
    if (instrs.empty())
    {
        std::cerr << "No instruments in " << instr_path << "\n";
        return 1;
    }

    for (const auto & instr : instrs)
    {
        std::cout << "contract      : " << instr << " (client subscribes via demo_amqmd)\n";
    }

    auto md = std::make_shared<md_exchange_t>(
        ctp_md.ip, ctp_md.broker, ctp_md.user, ctp_md.password);
    auto server = std::make_unique<amqp::md_server_t>(host, port, user, password, md);

    std::cout << "publishing market data (Ctrl+C to stop)...\n";
    std::cout << "Pair with: build/ploutus/demo_amqmd (or amqmd.py)\n";

    while (true)
    {
        std::this_thread::sleep_for(std::chrono::seconds(status_interval > 0 ? status_interval : 60));
    }

    return 0;
}
