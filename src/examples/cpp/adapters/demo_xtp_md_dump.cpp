/*
 * 2026 Hvate
 * All rights reserved.
 *
 * demo_xtp_md_dump — XTP 实盘行情 -> TickDumper -> FileSysDb。
 * 与 src/examples/python/adapters/xtp.py 同一条链路。
 *
 * 需要 PLOUTUS_BUILD_XTP=ON，柜台库放在 src/adapters/xtp/ 下。账号从环境变量读，代码里不写账号。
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
    struct xtp_md_config_t
    {
        std::string ip;
        std::string broker;
        std::string user;
        std::string password;
        std::string location;
    };

    inline bool load_xtp_md_config(xtp_md_config_t& cfg, std::string& err)
    {
        cfg.ip = getenv_or("PLOUTUS_XTP_MD_IP", "");
        cfg.broker = getenv_or("PLOUTUS_XTP_MD_BROKER", "");
        cfg.user = getenv_or("PLOUTUS_XTP_MD_USER", "");
        cfg.password = getenv_or("PLOUTUS_XTP_MD_PASSWORD", "");
        cfg.location = getenv_or("PLOUTUS_XTP_MD_LOCATION", "sh");

        if (cfg.ip.empty())
        {
            err = "PLOUTUS_XTP_MD_IP is required (e.g. tcp://host:port)";
            return false;
        }

        if (cfg.broker.empty())
        {
            err = "PLOUTUS_XTP_MD_BROKER is required (XTP client id)";
            return false;
        }

        if (cfg.user.empty() || cfg.password.empty())
        {
            err = "PLOUTUS_XTP_MD_USER and PLOUTUS_XTP_MD_PASSWORD are required";
            return false;
        }

        if (cfg.location != "sh" && cfg.location != "sz")
        {
            err = "PLOUTUS_XTP_MD_LOCATION must be sh or sz";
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
    print_banner("C++ demo: XTP market data dump (TickDumper)");

    xtp_md_config_t cfg;
    std::string cfg_err;
    if (!load_xtp_md_config(cfg, cfg_err))
    {
        std::cerr << cfg_err << "\n"
                  << "Example:\n"
                  << "  export PLOUTUS_XTP_MD_IP=tcp://host:port\n"
                  << "  export PLOUTUS_XTP_MD_BROKER=1\n"
                  << "  export PLOUTUS_XTP_MD_USER=...\n"
                  << "  export PLOUTUS_XTP_MD_PASSWORD=...\n"
                  << "  export PLOUTUS_XTP_MD_LOCATION=sh   # or sz\n"
                  << "  build/ploutus/demo_xtp_md_dump\n";
        return 1;
    }

    const auto db_root = getenv_or("PLOUTUS_XTP_DB", "xtp_futures");
    const auto instr_path = instrs_file();
    const int level = static_cast<int>(std::atol(getenv_or("PLOUTUS_DUMP_LEVEL", "1").c_str()));
    const int connect_delay =
        static_cast<int>(std::atol(getenv_or("PLOUTUS_XTP_CONNECT_DELAY", "1").c_str()));
    const int status_interval =
        static_cast<int>(std::atol(getenv_or("PLOUTUS_STATUS_INTERVAL", "60").c_str()));

    std::cout << "xtp md ip     : " << cfg.ip << "\n";
    std::cout << "xtp client id : " << cfg.broker << "\n";
    std::cout << "xtp user      : " << cfg.user << "\n";
    std::cout << "xtp location  : " << cfg.location << "\n";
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

    auto md = std::make_shared<xtp::md_exchange_t>(
        cfg.ip, cfg.broker, cfg.user, cfg.password, cfg.location);
    if (connect_delay > 0) std::this_thread::sleep_for(std::chrono::seconds(connect_delay));

    auto db = std::make_shared<db_t>(boost::filesystem::path(db_root));

    std::vector<std::shared_ptr<tick_dumper_t>> dumpers;
    dumpers.reserve(instrs.size());
    for (const auto& instr : instrs)
    {
        std::cout << "subscribe     : " << instr << " (level " << level << ")\n";
        dumpers.push_back(tick_dumper_t::new_tick_dumper(md, db, instr, level));
    }

    std::cout << "listening for XTP market data (Ctrl+C to stop)...\n";
    std::cout << "Python peer: src/examples/python/adapters/xtp.py\n";

    while (true)
    {
        std::this_thread::sleep_for(std::chrono::seconds(status_interval > 0 ? status_interval : 60));
    }

    return 0;
}
