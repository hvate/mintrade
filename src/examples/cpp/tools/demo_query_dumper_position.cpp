/*
 * 2026 Hvate
 * All rights reserved.
 *
 * demo_query_dumper_position — query_dumper_t 查询持仓并落盘（↔ query_position.py）。
 *
 * 默认使用模拟 Td（无需 CTP）；设置 PLOUTUS_USE_CTP=1 时需有效柜台凭证。
 */

#include "demo_common.hpp"
#include "demo_query_mock_td.hpp"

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
        return getenv_or("PLOUTUS_QUERY_OUTPUT", "output_position");
    }

} // namespace

int main(int argc, char** argv)
{
    (void)argc;
    (void)argv;

    init_logging();
    print_banner("C++ demo: query_dumper position");

    const auto out_dir = query_out_dir();
    const auto out_name = output_file();
    const auto out_path = out_dir + "/" + out_name;
    const auto use_ctp = getenv_or("PLOUTUS_USE_CTP", "") == "1";

    std::cout << "output db   : " << out_dir << "\n";
    std::cout << "storage key : " << out_name << "\n";
    std::cout << "mode        : " << (use_ctp ? "ctp (not wired in demo)" : "mock-td") << "\n";

    if (use_ctp)
    {
        std::cerr << "PLOUTUS_USE_CTP=1 requires live CTP Td with PLOUTUS_CTP_CONFIG.\n"
                  << "This demo uses mock Td by default; see query_position.py for live CTP.\n";
        return 1;
    }

    if (boost::filesystem::exists(boost::filesystem::path(out_path))) boost::filesystem::remove(boost::filesystem::path(out_path));

    auto td = std::make_shared<query_mock_td_t>();
    auto database = std::make_shared<db_t>(boost::filesystem::path(out_dir));
    auto qd = query_dumper_t::new_query_dumper(td, database, out_name);

    std::cout << "query_position()\n";
    qd->query_position();
    std::this_thread::sleep_for(std::chrono::milliseconds(50));

    std::uintmax_t bytes = 0;
    if (boost::filesystem::exists(boost::filesystem::path(out_path))) bytes = boost::filesystem::file_size(boost::filesystem::path(out_path));

    std::cout << "---\n";
    std::cout << "output bytes : " << bytes << " -> " << out_path << "\n";

    if (bytes == 0)
    {
        std::cerr << "ERROR: no query output written\n";
        return 1;
    }
    return 0;
}
