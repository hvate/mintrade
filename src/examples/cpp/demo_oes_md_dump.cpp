/*
 * 2026 Hvate
 * All rights reserved.
 *
 * Demo — OES (宽睿 MDS) live L2 market data -> TickDumper -> FileSysDb.
 * Same pipeline as src/examples/python/oes.py.
 *
 * Requires PLOUTUS_BUILD_OES=ON and vendor libs under src/adapters/oes/.
 * Credentials via environment (no hardcoded accounts).
 */

#include "demo_common.hpp"

#include <md_exchange_t.h>
#include <ploutus/pricer/tick_dumper_t.h>

#include <memory>
#include <thread>

using namespace ploutus;
using namespace ploutus::examples;
using ploutus::pricer::tick_dumper_t;
using ploutus::protobuf::db_t;

namespace
{
    struct oes_md_config_t
    {
        std::string ip;
        std::string user;
        std::string password;
    };

    inline bool load_oes_md_config(oes_md_config_t & cfg, std::string & err)
    {
        cfg.ip = getenv_or("PLOUTUS_OES_MD_IP", "");
        cfg.user = getenv_or("PLOUTUS_OES_MD_USER", "");
        cfg.password = getenv_or("PLOUTUS_OES_MD_PASSWORD", "");

        if (cfg.ip.empty())
        {
            err = "PLOUTUS_OES_MD_IP is required (e.g. tcp://host:port)";
            return false;
        }

        if (cfg.user.empty() || cfg.password.empty())
        {
            err = "PLOUTUS_OES_MD_USER and PLOUTUS_OES_MD_PASSWORD are required";
            return false;
        }
        return true;
    }

} // namespace

int main(int argc, char ** argv)
{
    (void)argc;
    (void)argv;

    init_logging();
    print_banner("C++ demo: OES market data dump (TickDumper)");

    oes_md_config_t cfg;
    std::string cfg_err;
    if (!load_oes_md_config(cfg, cfg_err))
    {
        std::cerr << cfg_err << "\n"
                  << "Example:\n"
                  << "  export PLOUTUS_OES_MD_IP=tcp://host:port\n"
                  << "  export PLOUTUS_OES_MD_USER=...\n"
                  << "  export PLOUTUS_OES_MD_PASSWORD=...\n"
                  << "  export PLOUTUS_CONFIG_DIR=config\n"
                  << "  build/bin/demo_oes_md_dump\n";
        return 1;
    }

    const auto db_root = getenv_or("PLOUTUS_OES_DB", "oes_db");
    const auto instr_path = instrs_file();
    const int level = static_cast<int>(std::atol(getenv_or("PLOUTUS_DUMP_LEVEL", "1").c_str()));
    const int connect_delay =
        static_cast<int>(std::atol(getenv_or("PLOUTUS_OES_CONNECT_DELAY", "1").c_str()));
    const int status_interval =
        static_cast<int>(std::atol(getenv_or("PLOUTUS_STATUS_INTERVAL", "60").c_str()));

    std::cout << "oes md ip    : " << cfg.ip << "\n";
    std::cout << "oes user     : " << cfg.user << "\n";
    std::cout << "db root      : " << db_root << "\n";
    std::cout << "instrs file  : " << instr_path << "\n";
    std::cout << "dump level   : " << level << "\n";

    if (!boost::filesystem::exists(boost::filesystem::path(instr_path)))
    {
        std::cerr << "Missing instrs file: " << instr_path << "\n"
                  << "Create one (see config/instrs.txt), set PLOUTUS_INSTRS_FILE,\n"
                  << "or set PLOUTUS_CONFIG_DIR to the directory containing instrs.txt.\n";
        return 1;
    }

    const auto instrs = load_instrs(instr_path);
    if (instrs.empty())
    {
        std::cerr << "No instruments in " << instr_path << "\n";
        return 1;
    }

    auto md = std::make_shared<oes::md_exchange_t>(cfg.ip, cfg.user, cfg.password);
    if (connect_delay > 0)
    {
        std::this_thread::sleep_for(std::chrono::seconds(connect_delay));
    }

    auto db = std::make_shared<db_t>(boost::filesystem::path(db_root));

    std::vector<std::shared_ptr<tick_dumper_t>> dumpers;
    dumpers.reserve(instrs.size());
    for (const auto & instr : instrs)
    {
        std::cout << "subscribe    : " << instr << " (level " << level << ")\n";
        dumpers.push_back(tick_dumper_t::new_tick_dumper(md, db, instr, level));
    }

    std::cout << "listening for OES L2 market data (Ctrl+C to stop)...\n";
    std::cout << "Python peer: src/examples/python/oes.py\n";
    std::cout << "Unified L2 demo: demo_md_l2_dump (PLOUTUS_MD_L2_VENDOR=oes)\n";

    while (true)
    {
        std::this_thread::sleep_for(std::chrono::seconds(status_interval > 0 ? status_interval : 60));
    }

    return 0;
}
