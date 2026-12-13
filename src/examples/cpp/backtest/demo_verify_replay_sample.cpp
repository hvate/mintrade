/*
 * 2026 Hvate
 * All rights reserved.
 *
 * Demo — verify length-prefixed tick replay file (market_data_t records).
 *
 * Same role as src/examples/python/backtest/verify_replay_sample.py and mddata.py.
 */

#include "demo_common.hpp"

#include "protobuf/market_data_t.pb.h"

#include <boost/filesystem.hpp>

using namespace ploutus;
using namespace ploutus::examples;
using ploutus::protobuf::market_data_t;

namespace
{
    void print_tick(const char* label, const market_data_t& md)
    {
        std::cout << "--- " << label << " ---\n";
        std::cout << "  contract: " << md.contract() << "\n";
        std::cout << "  tradingday: " << md.tradingday() << "\n";
        std::cout << "  lastprice: " << md.lastprice() << "\n";
        std::cout << "  volume: " << md.volume() << "\n";
        std::cout << "  total_volume: " << md.total_volume() << "\n";
        if (md.has_timestamps())
        {
            std::cout << "  exchange_ts: " << md.timestamps().exchange() << "\n";
            std::cout << "  dataserver_ts: " << md.timestamps().dataserver() << "\n";
        }

        if (md.bid_size() > 0)
        {
            std::cout << "  best_bid: " << md.bid(0).price() << " " << md.bid(0).volume() << "\n";
        }

        if (md.ask_size() > 0)
        {
            std::cout << "  best_ask: " << md.ask(0).price() << " " << md.ask(0).volume() << "\n";
        }
    }

    std::vector<market_data_t> read_ticks(const std::string& path)
    {
        std::ifstream in(path, std::ios::binary);
        if (!in)
        {
            throw std::runtime_error("cannot open: " + path);
        }

        std::vector<market_data_t> ticks;
        uint32_t size = 0;
        while (in.read(reinterpret_cast<char*>(&size), sizeof(size)))
        {
            if (!in)
            {
                throw std::runtime_error("truncated size header");
            }

            std::string payload(size, '\0');
            if (!in.read(&payload[0], static_cast<std::streamsize>(size)))
            {
                throw std::runtime_error("truncated protobuf payload");
            }
            market_data_t md;
            if (!md.ParseFromString(payload))
            {
                throw std::runtime_error("protobuf parse failed");
            }

            ticks.push_back(md);
        }
        return ticks;
    }

} // namespace

int main(int argc, char** argv)
{
    init_logging();
    print_banner("C++ demo: verify replay sample");

    const std::string path = (argc > 1) ? argv[1] : tick_replay_file();
    std::cout << "path: " << path << "\n";

    if (!boost::filesystem::exists(boost::filesystem::path(path)))
    {
        std::cerr << "Missing replay file: " << path << "\n";
        return 1;
    }

    try
    {
        const auto ticks = read_ticks(path);
        std::cout << "tick_count: " << ticks.size() << "\n";
        if (ticks.empty())
        {
            return 0;
        }

        print_tick("first", ticks.front());
        if (ticks.size() > 1)
        {
            print_tick("last", ticks.back());
        }
    }
    catch (const std::exception& ex)
    {
        std::cerr << "verify failed: " << ex.what() << "\n";
        return 1;
    }

    return 0;
}
