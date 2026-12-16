/*
 * 2026 Hvate
 * All rights reserved.
 *
 * demo_generate_replay_sample — 生成长度前缀 *.new 录播小样（↔ generate_replay_sample.py）。
 *
 * 写入 market_data_t 序列化帧：<uint32_le len><protobuf payload>…
 * 默认输出 tick_replay_file()（rb<交易日>.new），可用 argv 或 PLOUTUS_REPLAY_FILE 覆盖。
 */

#include "demo_common.hpp"

#include <protobuf/market_data_t.pb.h>

#include <cstdint>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace ploutus;
using namespace ploutus::examples;
using ploutus::protobuf::market_data_t;

namespace
{
    constexpr int kDefaultNumTicks = 40;
    constexpr uint64_t kTickNs = 500000000ULL; // 500 ms

    std::string replay_contract()
    {
        return getenv_or("PLOUTUS_REPLAY_CONTRACT", "rb1705");
    }

    uint64_t session_base_ns()
    {
        return 9ULL * 3600ULL * 1000000000ULL;
    }

    double base_price_for_contract(const std::string& contract)
    {
        const auto custom = getenv_or("PLOUTUS_REPLAY_BASE_PX", "");
        if (!custom.empty()) return std::atof(custom.c_str());
        return contract.size() >= 2 && contract.compare(0, 2, "cu") == 0 ? 47250.0 : 3200.0;
    }

    market_data_t make_tick(int i, const std::string& contract, const std::string& day,
                            double base_px, uint64_t base_ns)
    {
        const double px = base_px + static_cast<double>(i % 7) * 10.0
                          - static_cast<double>(i % 5) * 5.0;
        const double spread = 10.0;
        const int vol_delta = 2 + (i % 4);
        const int cum_vol = (i + 1) * vol_delta;
        const uint64_t exch_ts = base_ns + static_cast<uint64_t>(i) * kTickNs;
        const uint64_t ds_ts = exch_ts + 1000000ULL;

        market_data_t md;
        md.set_contract(contract);
        md.set_tradingday(day);
        md.mutable_timestamps()->set_exchange(exch_ts);
        md.mutable_timestamps()->set_dataserver(ds_ts);
        md.set_lastprice(px);
        md.set_volume(vol_delta);
        md.set_total_volume(cum_vol);
        md.set_turnover(px * vol_delta * 5);
        md.set_total_turnover(px * cum_vol * 5);
        md.set_openinterest(198000 + i * 12);
        md.set_open_price(base_px);
        md.set_highest_price(std::max(base_px, px));
        md.set_lowest_price(std::min(base_px - 30.0, px));
        md.set_prev_close_price(base_px - 120.0);
        md.set_max_price(base_px + 2500.0);
        md.set_min_price(base_px - 2500.0);

        for (int level = 0; level < 5; ++level)
        {
            const double offset = static_cast<double>(level) * 10.0;
            auto* bid = md.add_bid();
            bid->set_price(px - spread - offset);
            bid->set_volume(8 + level * 3 + (i % 3));
            bid->set_orders(2 + level);
            auto* ask = md.add_ask();
            ask->set_price(px + spread + offset);
            ask->set_volume(7 + level * 2 + (i % 4));
            ask->set_orders(2 + level);
        }
        return md;
    }

    void write_replay(const std::string& path, int num_ticks, const std::string& contract,
                      const std::string& day, double base_px)
    {
        namespace fs = boost::filesystem;
        const fs::path out(path);
        const fs::path parent = out.parent_path();
        if (!parent.empty() && !fs::exists(parent)) fs::create_directories(parent);

        std::ofstream out_file(path, std::ios::binary | std::ios::trunc);
        if (!out_file) throw std::runtime_error("cannot open for write: " + path);

        const uint64_t base_ns = session_base_ns();
        for (int i = 0; i < num_ticks; ++i)
        {
            const market_data_t md = make_tick(i, contract, day, base_px, base_ns);
            const std::string payload = md.SerializeAsString();
            const uint32_t size = static_cast<uint32_t>(payload.size());
            out_file.write(reinterpret_cast<const char*>(&size), sizeof(size));
            out_file.write(payload.data(), static_cast<std::streamsize>(payload.size()));
        }

        if (!out_file) throw std::runtime_error("write failed: " + path);
    }

} // namespace

int main(int argc, char** argv)
{
    init_logging();
    print_banner("C++ demo: generate replay sample (*.new)");

    int num_ticks = kDefaultNumTicks;
    if (argc > 1)
    {
        num_ticks = std::max(1, std::atoi(argv[1]));
    }
    else
    {
        const auto env_num = getenv_or("PLOUTUS_REPLAY_NUM_TICKS", "");
        if (!env_num.empty()) num_ticks = std::max(1, std::atoi(env_num.c_str()));
    }

    const std::string out_path =
        (argc > 2) ? argv[2] : tick_replay_file();
    const auto contract = replay_contract();
    const auto day = trading_day();
    const double base_px = base_price_for_contract(contract);

    std::cout << "output path : " << out_path << "\n";
    std::cout << "contract    : " << contract << "\n";
    std::cout << "num ticks   : " << num_ticks << "\n";
    std::cout << "base price  : " << base_px << "\n";

    try
    {
        write_replay(out_path, num_ticks, contract, day, base_px);
    }
    catch (const std::exception& ex)
    {
        std::cerr << "ERROR: " << ex.what() << "\n";
        return 1;
    }

    const auto bytes = boost::filesystem::file_size(boost::filesystem::path(out_path));
    std::cout << "--- result ---\n";
    std::cout << "Wrote " << num_ticks << " ticks (" << bytes << " bytes) to " << out_path << "\n";
    std::cout << "Verify: ./build/ploutus/demo_verify_replay_sample " << out_path << "\n";
    return 0;
}
