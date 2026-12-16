/*
 * 2026 Hvate
 * All rights reserved.
 *
 * demo_print_market_update_factors — 只读打印 *.market_update 中的 tick 与因子（不启动 Ss）。
 *
 * 对应 src/examples/python/backtest/print_market_update_factors.py。
 * 需先运行 demo_dump_market_update 或 dump_market_update.py 生成录播文件。
 */

#include "demo_common.hpp"

#include <ploutus/utils/endian_t.h>
#include <protobuf/market_update_t.pb.h>

#include <fstream>
#include <iomanip>
#include <sstream>

using namespace ploutus;
using namespace ploutus::examples;
using ploutus::protobuf::market_update_t;
using ploutus::endian::little_to_native_inplace;

namespace
{
    std::string format_signals(const market_update_t& upd)
    {
        if (upd.signals_size() == 0) return "(no signals)";
        std::ostringstream oss;
        for (int i = 0; i < upd.signals_size(); ++i)
        {
            if (i > 0) oss << "  ";

            const auto& sig = upd.signals(i);
            oss << sig.name() << "=" << std::setprecision(6) << sig.value();
        }

        return oss.str();
    }

} // namespace

int main(int argc, char** argv)
{
    (void)argc;
    (void)argv;

    init_logging();
    print_banner("C++ demo: print market_update factors");

    const auto update_file = market_update_file();
    const std::size_t max_rows = static_cast<std::size_t>(
        std::max(1L, std::atol(getenv_or("PLOUTUS_PRINT_MAX_ROWS", "20").c_str())));

    std::cout << "market_update: " << update_file << "\n";
    std::cout << "max rows     : " << max_rows << "\n";
    std::cout << "---\n";

    if (!boost::filesystem::exists(boost::filesystem::path(update_file)))
    {
        std::cerr << "Missing market_update: " << update_file << "\n"
                  << "Run: bash scripts/run-ploutus.sh python2 src/examples/python/backtest/dump_market_update.py\n"
                  << "  or: ./build/ploutus/demo_dump_market_update\n";
        return 1;
    }

    std::ifstream in(update_file, std::ios::binary);
    if (!in)
    {
        std::cerr << "ERROR: cannot open " << update_file << "\n";
        return 1;
    }

    std::size_t rows = 0;
    while (rows < max_rows)
    {
        uint32_t size = 0;
        if (!in.read(reinterpret_cast<char*>(&size), sizeof(size))) break;

        little_to_native_inplace(size);
        std::string payload(size, '\0');
        if (!in.read(&payload[0], size))
        {
            std::cerr << "ERROR: truncated record at row " << rows << "\n";
            return 1;
        }

        market_update_t upd;
        if (!upd.ParseFromString(payload))
        {
            std::cerr << "ERROR: corrupt protobuf at row " << rows << "\n";
            return 1;
        }

        const auto& md = upd.market_data();
        std::cout << "[" << rows << "] " << md.contract()
                  << " last=" << std::fixed << std::setprecision(4) << md.lastprice()
                  << " exch_ts=" << md.timestamps().exchange() << "\n";
        std::cout << "     factors: " << format_signals(upd) << "\n";
        ++rows;
    }

    if (rows == 0)
    {
        std::cerr << "ERROR: file empty or corrupt\n";
        return 1;
    }

    if (rows >= max_rows) std::cout << "... (truncated, set PLOUTUS_PRINT_MAX_ROWS to see more)\n";

    std::cout << "---\n";
    std::cout << "rows printed: " << rows << "\n";
    return 0;
}
