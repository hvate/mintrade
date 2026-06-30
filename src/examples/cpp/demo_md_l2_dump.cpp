/*
 * 2026 Hvate
 * All rights reserved.
 *
 * Demo — L2 / depth live market data -> TickDumper -> FileSysDb.
 * Same pipeline as src/examples/python/md_l2_template.py.
 *
 * Select vendor with PLOUTUS_MD_L2_VENDOR (default remd). Only adapters
 * enabled at CMake time (PLOUTUS_BUILD_*) are available.
 */

#include "demo_common.hpp"

#include <ploutus/interface/sender_i.h>
#include <ploutus/pricer/tick_dumper_t.h>

#include <algorithm>
#include <cctype>
#include <memory>
#include <sstream>
#include <thread>
#include <vector>

#ifdef PLOUTUS_DEMO_L2_REMD
#include <remd/md_exchange_t.h>
#endif
#ifdef PLOUTUS_DEMO_L2_OES
#include <oes/md_exchange_t.h>
#endif
#ifdef PLOUTUS_DEMO_L2_SIPUI
#include <sipui/md_exchange_t.h>
#endif
#ifdef PLOUTUS_DEMO_L2_OESCAP
#include <oescap/md_exchange_t.h>
#endif
#ifdef PLOUTUS_DEMO_L2_USTPL2
#include <ustpl2/md_exchange_t.h>
#endif
#ifdef PLOUTUS_DEMO_L2_GXL2P
#include <gxl2p/md_exchange_t.h>
#endif
#ifdef PLOUTUS_DEMO_L2_DCEL2
#include <dcel2/md_exchange_t.h>
#endif
#ifdef PLOUTUS_DEMO_L2_GXMD
#include <gxmd/md_exchange_t.h>
#endif
#ifdef PLOUTUS_DEMO_L2_DFITC
#include <dfitc/l2md_exchange_t.h>
#endif

using namespace ploutus;
using namespace ploutus::examples;
using ploutus::i::sender_i;
using ploutus::pricer::tick_dumper_t;
using ploutus::protobuf::db_t;

namespace
{
    struct l2_md_config_t
    {
        std::string vendor;
        std::string ip;
        std::string broker;
        std::string user;
        std::string password;
        std::string location;
    };

    inline std::string to_lower(std::string s)
    {
        std::transform(s.begin(), s.end(), s.begin(),
            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return s;
    }

    inline std::string normalize_vendor(std::string vendor)
    {
        vendor = to_lower(std::move(vendor));
        if (vendor == "ustp_l2")
        {
            return "ustpl2";
        }

        if (vendor == "gxl2")
        {
            return "gxmd";
        }

        if (vendor == "cffexl2")
        {
            return "gxl2p";
        }

        if (vendor == "xspeed_l2" || vendor == "dfitc-l2" || vendor == "dfitc_l2")
        {
            return "dfitc_l2";
        }
        return vendor;
    }

    inline void append_vendor_name(std::vector<std::string> & names, const char * name)
    {
        names.push_back(name);
    }

    inline std::vector<std::string> compiled_l2_vendors()
    {
        std::vector<std::string> names;
    #ifdef PLOUTUS_DEMO_L2_REMD
        append_vendor_name(names, "remd");
    #endif
    #ifdef PLOUTUS_DEMO_L2_OES
        append_vendor_name(names, "oes");
    #endif
    #ifdef PLOUTUS_DEMO_L2_SIPUI
        append_vendor_name(names, "sipui");
    #endif
    #ifdef PLOUTUS_DEMO_L2_OESCAP
        append_vendor_name(names, "oescap");
    #endif
    #ifdef PLOUTUS_DEMO_L2_USTPL2
        append_vendor_name(names, "ustpl2");
    #endif
    #ifdef PLOUTUS_DEMO_L2_GXL2P
        append_vendor_name(names, "gxl2p");
    #endif
    #ifdef PLOUTUS_DEMO_L2_DCEL2
        append_vendor_name(names, "dcel2");
    #endif
    #ifdef PLOUTUS_DEMO_L2_GXMD
        append_vendor_name(names, "gxmd");
    #endif
    #ifdef PLOUTUS_DEMO_L2_DFITC
        append_vendor_name(names, "dfitc_l2");
    #endif
        return names;
    }

    inline bool load_l2_md_config(l2_md_config_t & cfg, std::string & err)
    {
        cfg.vendor = normalize_vendor(getenv_or("PLOUTUS_MD_L2_VENDOR", "remd"));
        cfg.ip = getenv_or("PLOUTUS_MD_L2_IP", "");
        cfg.broker = getenv_or("PLOUTUS_MD_L2_BROKER", "");
        cfg.user = getenv_or("PLOUTUS_MD_L2_USER", "");
        cfg.password = getenv_or("PLOUTUS_MD_L2_PASSWORD", "");
        cfg.location = getenv_or("PLOUTUS_MD_L2_LOCATION", "");

        if (cfg.ip.empty())
        {
            err = "PLOUTUS_MD_L2_IP is required (e.g. tcp://host:port)";
            return false;
        }

        if (cfg.user.empty() || cfg.password.empty())
        {
            err = "PLOUTUS_MD_L2_USER and PLOUTUS_MD_L2_PASSWORD are required";
            return false;
        }
        return true;
    }

    inline std::shared_ptr<sender_i> make_l2_md(const l2_md_config_t & cfg, std::string & err)
    {
    #ifdef PLOUTUS_DEMO_L2_REMD
        if (cfg.vendor == "remd")
        {
            return std::make_shared<remd::md_exchange_t>(
                cfg.ip, cfg.broker, cfg.user, cfg.password, cfg.location);
        }
    #endif
    #ifdef PLOUTUS_DEMO_L2_OES
        if (cfg.vendor == "oes")
        {
            return std::make_shared<oes::md_exchange_t>(cfg.ip, cfg.user, cfg.password);
        }
    #endif
    #ifdef PLOUTUS_DEMO_L2_SIPUI
        if (cfg.vendor == "sipui")
        {
            return std::make_shared<sipui::md_exchange_t>(cfg.ip, cfg.user, cfg.password);
        }
    #endif
    #ifdef PLOUTUS_DEMO_L2_OESCAP
        if (cfg.vendor == "oescap")
        {
            return std::make_shared<oescap::md_exchange_t>(
                cfg.ip, cfg.broker, cfg.user, cfg.password, cfg.location);
        }
    #endif
    #ifdef PLOUTUS_DEMO_L2_USTPL2
        if (cfg.vendor == "ustpl2")
        {
            return std::make_shared<ustpl2::md_exchange_t>(
                cfg.ip, cfg.broker, cfg.user, cfg.password, cfg.location);
        }
    #endif
    #ifdef PLOUTUS_DEMO_L2_GXL2P
        if (cfg.vendor == "gxl2p")
        {
            return std::make_shared<gxl2p::md_exchange_t>(
                cfg.ip, cfg.broker, cfg.user, cfg.password, cfg.location);
        }
    #endif
    #ifdef PLOUTUS_DEMO_L2_DCEL2
        if (cfg.vendor == "dcel2")
        {
            return std::make_shared<dcel2::md_exchange_t>(
                cfg.ip, cfg.broker, cfg.user, cfg.password, cfg.location);
        }
    #endif
    #ifdef PLOUTUS_DEMO_L2_GXMD
        if (cfg.vendor == "gxmd")
        {
            return std::make_shared<gxl2::md_exchange_t>(
                cfg.ip, cfg.broker, cfg.user, cfg.password, cfg.location);
        }
    #endif
    #ifdef PLOUTUS_DEMO_L2_DFITC
        if (cfg.vendor == "dfitc_l2")
        {
            return std::make_shared<dfitc::l2md_exchange_t>(
                cfg.ip, cfg.broker, cfg.user, cfg.password);
        }
    #endif

        const auto compiled = compiled_l2_vendors();
        std::ostringstream oss;
        oss << "unknown or unavailable PLOUTUS_MD_L2_VENDOR=" << cfg.vendor;
        if (!compiled.empty())
        {
            oss << " (built: ";
            for (size_t i = 0; i < compiled.size(); ++i)
            {
                if (i > 0)
                {
                    oss << ", ";
                }
                oss << compiled[i];
            }
            oss << ")";
        }
        else
        {
            oss << " (no L2 adapters in this build; enable PLOUTUS_BUILD_REMD etc.)";
        }

        err = oss.str();
        return {};
    }

} // namespace

int main(int argc, char ** argv)
{
    (void)argc;
    (void)argv;

    init_logging();
    print_banner("C++ demo: L2 / depth market data dump (TickDumper)");

    const auto compiled = compiled_l2_vendors();
    if (compiled.empty())
    {
        std::cerr << "No L2 MD adapters were built into demo_md_l2_dump.\n"
                  << "Rebuild with e.g. -DPLOUTUS_BUILD_REMD=ON (see docs/ADAPTERS.md).\n";
        return 1;
    }

    l2_md_config_t cfg;
    std::string cfg_err;
    if (!load_l2_md_config(cfg, cfg_err))
    {
        std::cerr << cfg_err << "\n"
                  << "Example (REMD):\n"
                  << "  export PLOUTUS_MD_L2_VENDOR=remd\n"
                  << "  export PLOUTUS_MD_L2_IP=tcp://host:port\n"
                  << "  export PLOUTUS_MD_L2_USER=...\n"
                  << "  export PLOUTUS_MD_L2_PASSWORD=...\n"
                  << "  export PLOUTUS_CONFIG_DIR=config\n"
                  << "  build/ploutus/demo_md_l2_dump\n";
        return 1;
    }

    std::string md_err;
    auto md = make_l2_md(cfg, md_err);
    if (!md)
    {
        std::cerr << md_err << "\n";
        return 1;
    }

    const auto db_root = getenv_or("PLOUTUS_MD_L2_DB", "l2_futures");
    const auto instr_path = instrs_file();
    const int level = static_cast<int>(std::atol(getenv_or("PLOUTUS_DUMP_LEVEL", "1").c_str()));
    const int connect_delay =
        static_cast<int>(std::atol(getenv_or("PLOUTUS_MD_L2_CONNECT_DELAY", "1").c_str()));
    const int status_interval =
        static_cast<int>(std::atol(getenv_or("PLOUTUS_STATUS_INTERVAL", "60").c_str()));

    std::cout << "l2 vendor    : " << cfg.vendor << "\n";
    std::cout << "md ip        : " << cfg.ip << "\n";
    std::cout << "broker       : " << (cfg.broker.empty() ? "(empty)" : cfg.broker) << "\n";
    std::cout << "user         : " << cfg.user << "\n";
    std::cout << "location     : " << (cfg.location.empty() ? "(empty)" : cfg.location) << "\n";
    std::cout << "db root      : " << db_root << "\n";
    std::cout << "instrs file  : " << instr_path << "\n";
    std::cout << "dump level   : " << level << "\n";
    std::cout << "built vendors: ";
    for (size_t i = 0; i < compiled.size(); ++i)
    {
        if (i > 0)
        {
            std::cout << ", ";
        }
        std::cout << compiled[i];
    }
    std::cout << "\n";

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

    std::cout << "listening for L2 market data (Ctrl+C to stop)...\n";
    std::cout << "Python peer: src/examples/python/md_l2_template.py\n";
    std::cout << "See docs/ADAPTERS.md for L2pb vs L5 fields per vendor.\n";

    while (true)
    {
        std::this_thread::sleep_for(std::chrono::seconds(status_interval > 0 ? status_interval : 60));
    }

    return 0;
}
