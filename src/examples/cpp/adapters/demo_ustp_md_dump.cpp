/*
 * 2026 Hvate
 * All rights reserved.
 *
 * demo_ustp_md_dump — USTP 实盘行情 -> TickDumper -> FileSysDb。
 * 与 src/examples/python/adapters/ustp.py 同一条链路。
 *
 * 需要 PLOUTUS_BUILD_USTP=ON，柜台库放在 src/adapters/ustp/ 下。账号从环境变量读，代码里不写账号。
 */

#include "demo_common.hpp"

#include <md_exchange_t.h>
#include <ploutus/tools/tick_dumper_t.h>

#include <memory>
#include <thread>

using namespace ploutus;
using namespace ploutus::examples;
using ploutus::protobuf::db_t;
using ploutus::pricer::tick_dumper_t;

namespace
{
    struct ustp_md_config_t
    {
        std::string ip;
        std::string broker;
        std::string user;
        std::string password;
    };

    inline bool load_ustp_md_config(ustp_md_config_t& cfg, std::string& err)
    {
        cfg.ip = getenv_or("PLOUTUS_USTP_MD_IP", "");
        cfg.broker = getenv_or("PLOUTUS_USTP_MD_BROKER", "");
        cfg.user = getenv_or("PLOUTUS_USTP_MD_USER", "");
        cfg.password = getenv_or("PLOUTUS_USTP_MD_PASSWORD", "");

        if (cfg.ip.empty())
        {
            err = "PLOUTUS_USTP_MD_IP is required (e.g. tcp://host:port)";
            return false;
        }

        if (cfg.broker.empty())
        {
            err = "PLOUTUS_USTP_MD_BROKER is required";
            return false;
        }

        if (cfg.user.empty() || cfg.password.empty())
        {
            err = "PLOUTUS_USTP_MD_USER and PLOUTUS_USTP_MD_PASSWORD are required";
            return false;
        }
        return true;
    }

} // namespace

int main(int argc, char** argv)
{
    (void)argc;
    (void)argv;

    init_logging();
    print_banner("C++ demo: USTP market data dump (TickDumper)");

    ustp_md_config_t cfg;
    std::string cfg_err;
    if (!load_ustp_md_config(cfg, cfg_err))
    {
        std::cerr << cfg_err << "\n"
                  << "Example:\n"
                  << "  export PLOUTUS_USTP_MD_IP=tcp://host:port\n"
                  << "  export PLOUTUS_USTP_MD_BROKER=0129\n"
                  << "  export PLOUTUS_USTP_MD_USER=...\n"
                  << "  export PLOUTUS_USTP_MD_PASSWORD=...\n"
                  << "  build/ploutus/demo_ustp_md_dump\n";
        return 1;
    }

    const auto db_root = getenv_or("PLOUTUS_USTP_DB", "ustp_futures");
    const auto instr_path = instrs_file();
    const int level = static_cast<int>(std::atol(getenv_or("PLOUTUS_DUMP_LEVEL", "1").c_str()));
    const int connect_delay =
        static_cast<int>(std::atol(getenv_or("PLOUTUS_USTP_CONNECT_DELAY", "1").c_str()));
    const int status_interval =
        static_cast<int>(std::atol(getenv_or("PLOUTUS_STATUS_INTERVAL", "60").c_str()));

    std::cout << "ustp md ip    : " << cfg.ip << "\n";
    std::cout << "ustp broker   : " << cfg.broker << "\n";
    std::cout << "ustp user     : " << cfg.user << "\n";
    std::cout << "db root       : " << db_root << "\n";
    std::cout << "instrs file   : " << instr_path << "\n";
    std::cout << "dump level    : " << level << "\n";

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

    auto md = std::make_shared<ustp::md_exchange_t>(cfg.ip, cfg.broker, cfg.user, cfg.password);
    if (connect_delay > 0) std::this_thread::sleep_for(std::chrono::seconds(connect_delay));

    auto db = std::make_shared<db_t>(boost::filesystem::path(db_root));

    std::vector<std::shared_ptr<tick_dumper_t>> dumpers;
    dumpers.reserve(instrs.size());
    for (const auto& instr : instrs)
    {
        std::cout << "subscribe     : " << instr << " (level " << level << ")\n";
        dumpers.push_back(tick_dumper_t::new_tick_dumper(md, db, instr, level));
    }

    std::cout << "listening for USTP market data (Ctrl+C to stop)...\n";
    std::cout << "Python peer: src/examples/python/adapters/ustp.py\n";

    while (true)
    {
        std::this_thread::sleep_for(std::chrono::seconds(status_interval > 0 ? status_interval : 60));
    }

    return 0;
}
