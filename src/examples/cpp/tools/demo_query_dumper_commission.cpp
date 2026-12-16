/*
 * 2026 Hvate
 * All rights reserved.
 *
 * demo_query_dumper_commission — query_dumper_t 按合约查询手续费并落盘（↔ query_contract.py）。
 *
 * 默认使用模拟 Td（无需 CTP）；设置 PLOUTUS_USE_CTP=1 且配置 PLOUTUS_CTP_CONFIG
 * 时可走真实柜台（需有效凭证，勿提交密码）。
 */

#include "demo_common.hpp"
#include "demo_query_mock_td.hpp"

#include <protobuf/query_t.pb.h>
#include <ploutus/protobuf/db_t.h>
#include <ploutus/tools/query_dumper_t.h>

#include <thread>

using namespace ploutus;
using namespace ploutus::examples;
using ploutus::protobuf::db_t;
using ploutus::pricer::query_dumper_t;

namespace
{
    std::string query_out_dir()
    {
        return getenv_or("PLOUTUS_QUERY_OUT_DIR", replay_dir() + "/query_out");
    }

    std::string output_file()
    {
        return getenv_or("PLOUTUS_QUERY_OUTPUT", "output_contract");
    }

} // namespace

int main(int argc, char** argv)
{
    (void)argc;
    (void)argv;

    init_logging();
    print_banner("C++ demo: query_dumper commission");

    const auto out_dir = query_out_dir();
    const auto out_name = output_file();
    const auto out_path = out_dir + "/" + out_name;
    const auto use_ctp = getenv_or("PLOUTUS_USE_CTP", "") == "1";

    std::cout << "output db   : " << out_dir << "\n";
    std::cout << "storage key : " << out_name << "\n";
    std::cout << "mode        : " << (use_ctp ? "ctp (not wired in demo)" : "mock-td") << "\n";

    if (use_ctp)
    {
        std::cerr << "PLOUTUS_USE_CTP=1 requires demo_ctp_live connect path with valid PLOUTUS_CTP_CONFIG.\n"
                  << "This demo uses mock Td by default; unset PLOUTUS_USE_CTP or see query_contract.py for live CTP.\n";
        return 1;
    }

    const auto instrs_path = instrs_file();
    auto contracts = load_instrs(instrs_path);
    if (contracts.empty())
    {
        contracts.push_back(dump_contract());
        std::cout << "note: no instrs.txt; querying single contract " << contracts.front() << "\n";
    }
    else
    {
        std::cout << "instrs file : " << instrs_path << " (" << contracts.size() << " lines)\n";
    }

    if (boost::filesystem::exists(boost::filesystem::path(out_path))) boost::filesystem::remove(boost::filesystem::path(out_path));

    auto td = std::make_shared<query_mock_td_t>();
    auto database = std::make_shared<db_t>(boost::filesystem::path(out_dir));
    auto qd = query_dumper_t::new_query_dumper(td, database, out_name);

    for (const auto& contract : contracts)
    {
        std::cout << "query_comission: " << contract << "\n";
        qd->query_contract(contract);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }

    std::uintmax_t bytes = 0;
    if (boost::filesystem::exists(boost::filesystem::path(out_path))) bytes = boost::filesystem::file_size(boost::filesystem::path(out_path));

    std::cout << "---\n";
    std::cout << "queries sent : " << contracts.size() << "\n";
    std::cout << "output bytes : " << bytes << " -> " << out_path << "\n";

    if (bytes == 0)
    {
        std::cerr << "ERROR: no query output written\n";
        return 1;
    }
    return 0;
}
