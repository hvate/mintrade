/*
 * 2026 Hvate
 * All rights reserved.
 *
 * Unified CTP live demo — three tiers in one binary (demo_ctp_live).
 *
 * Modes (CLI flag or PLOUTUS_CTP_MODE):
 *   connect  — CTP Md+Td login, market subscribe, optional position query; no strategy
 *   strategy — Md -> Ss -> regression -> Ts -> Td (PLOUTUS_DEMO_DRY_RUN supported)
 *   full     — same as strategy with verbose pipeline documentation output
 *
 * Build: PLOUTUS_BUILD_CPP_EXAMPLES=ON, PLOUTUS_BUILD_CTP=ON.
 * Config: PLOUTUS_CTP_CONFIG or PLOUTUS_CTP_MD_* / PLOUTUS_CTP_TD_* (see ctp_config.example.json)
 *
 * Runtime:
 *   export PLOUTUS_CONFIG_DIR=src/examples/python
 *   build/ploutus/demo_ctp_live --connect
 *   build/ploutus/demo_ctp_live --strategy
 *   PLOUTUS_DEMO_DRY_RUN=1 build/ploutus/demo_ctp_live --full
 */

#include "demo_ctp_common.hpp"

using namespace ploutus::examples;
using namespace ploutus::examples::ctp_demo;

int main(int argc, char ** argv)
{
    init_logging();

    ctp_live_mode_t mode = ctp_live_mode_t::connect;
    if (!parse_ctp_live_mode(argc, argv, mode))
    {
        return 1;
    }

    ctp_runtime_config_t ctp_cfg;
    std::string err;
    if (!load_ctp_config(ctp_cfg, err))
    {
        std::cerr << "CTP config error: " << err << "\n\n"
                  << "Set PLOUTUS_CTP_CONFIG to a JSON file (see ctp_config.example.json)\n"
                  << "or export PLOUTUS_CTP_MD_* and PLOUTUS_CTP_TD_* variables.\n";
        return 1;
    }

    print_ctp_config_summary(ctp_cfg);
    const auto config_source = getenv_or("PLOUTUS_CTP_CONFIG", "(environment variables)");
    std::cout << "ctp config from : " << config_source << "\n";
    std::cout << "ctp mode        : " << mode_name(mode) << "\n";

    switch (mode)
    {
        case ctp_live_mode_t::connect:
            return run_connect_mode(ctp_cfg);
        case ctp_live_mode_t::strategy:
            return run_strategy_mode(ctp_cfg, false);
        case ctp_live_mode_t::full:
            return run_strategy_mode(ctp_cfg, true);
    }
    return 1;
}
