/*
 * 2026 Hvate
 * All rights reserved.
 *
 * market_data_t 一致快照：写端整条 tick 包在 begin_update / end_update 之间，
 * 跨线程 snapshot() / copy_from() 读到的各字段必须属于同一条 tick。
 */

#include <types/market_data_t.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <thread>
#include <vector>
#include <catch.hpp>

using ploutus::types::market_data_t;
using ploutus::types::market_snapshot_t;
using ploutus::types::market_data_update_t;

namespace
{
    // 第 k 条 tick：每个字段都能反推出 k
    void write_tick(market_data_t& md, uint64_t k)
    {
        market_data_update_t update(md);
        md.timestamps.exchange = k;
        md.timestamps.dataserver = k + 1;
        md.lastprice = static_cast<double>(k);
        md.volume = static_cast<int64_t>(k);
        md.turnover = static_cast<double>(k) * 10;
        md.openinterest = static_cast<int64_t>(k) + 7;
        for (std::size_t i = 0; i < market_snapshot_t::k_depth; ++i)
        {
            md.bid[i].price = static_cast<double>(k) - static_cast<double>(i);
            md.bid[i].volume = static_cast<int64_t>(k + i);
            md.ask[i].price = static_cast<double>(k) + 1 + static_cast<double>(i);
            md.ask[i].volume = static_cast<int64_t>(k + 2 * i);
        }
        md.max_price = static_cast<double>(k) + 100;
        md.min_price = static_cast<double>(k) - 100;
        md.open_price = static_cast<double>(k) + 0.5;
        md.lowest_price = static_cast<double>(k) - 0.5;
        md.highest_price = static_cast<double>(k) + 1.5;
    }

    // 快照的每个字段都来自同一条 tick
    bool is_one_tick(const market_snapshot_t& s)
    {
        const uint64_t k = s.timestamps.exchange;
        const double kd = static_cast<double>(k);
        bool ok = s.timestamps.dataserver == k + 1 && s.lastprice == kd && s.volume == static_cast<int64_t>(k)
            && s.turnover == kd * 10 && s.openinterest == static_cast<int64_t>(k) + 7
            && s.max_price == kd + 100 && s.min_price == kd - 100 && s.open_price == kd + 0.5
            && s.lowest_price == kd - 0.5 && s.highest_price == kd + 1.5;
        for (std::size_t i = 0; ok && i < market_snapshot_t::k_depth; ++i)
        {
            ok = s.bid[i].price == kd - static_cast<double>(i) && s.bid[i].volume == static_cast<int64_t>(k + i)
                && s.ask[i].price == kd + 1 + static_cast<double>(i) && s.ask[i].volume == static_cast<int64_t>(k + 2 * i);
        }
        return ok;
    }
}

TEST_CASE("market_data_t snapshot returns the last written tick", "[market_data]")
{
    market_data_t md;
    REQUIRE(md.seq.load() == 0);

    write_tick(md, 42);
    REQUIRE(md.seq.load() == 2);
    const auto s = md.snapshot();
    REQUIRE(s.timestamps.exchange == 42);
    REQUIRE(is_one_tick(s));

    market_data_t copy;
    copy.contract = "rb1705";
    copy.copy_from(md);
    REQUIRE(copy.contract == "rb1705");   // contract / is_accept 不随 tick 拷贝
    REQUIRE(is_one_tick(copy.snapshot()));
    REQUIRE(copy.snapshot().timestamps.exchange == 42);
}

TEST_CASE("market_data_t snapshot never mixes fields from two ticks under concurrent writes", "[market_data][concurrency]")
{
    market_data_t md;
    write_tick(md, 1);

    std::atomic<bool> stop{false};
    std::atomic<uint64_t> torn{0};
    std::atomic<uint64_t> reads{0};

    // 两个写端交替推进同一份行情（td_pats 与 md_cacher 会写同一对象），begin_update 互斥
    std::atomic<uint64_t> next{2};
    auto writer = [&]
    {
        while (!stop.load(std::memory_order_relaxed))
        {
            write_tick(md, next.fetch_add(1, std::memory_order_relaxed));
        }
    };

    auto reader = [&]
    {
        while (!stop.load(std::memory_order_relaxed))
        {
            const auto s = md.snapshot();
            if (!is_one_tick(s)) torn.fetch_add(1, std::memory_order_relaxed);
            reads.fetch_add(1, std::memory_order_relaxed);
        }
    };

    // copy_from 的目标也被别的线程读：拷贝本身也要是一条完整 tick
    market_data_t copy;
    auto copier = [&]
    {
        while (!stop.load(std::memory_order_relaxed))
        {
            copy.copy_from(md);
            if (!is_one_tick(copy.snapshot())) torn.fetch_add(1, std::memory_order_relaxed);
        }
    };

    std::vector<std::thread> threads;
    threads.emplace_back(writer);
    threads.emplace_back(writer);
    threads.emplace_back(reader);
    threads.emplace_back(reader);
    threads.emplace_back(copier);

    // 跑到读够一定次数（TSan 下更慢，给个时间上限）
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (reads.load() < 200000 && std::chrono::steady_clock::now() < deadline)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    stop = true;
    for (auto& t : threads)
    {
        t.join();
    }

    INFO("reads=" << reads.load() << " writes=" << next.load());
    REQUIRE(reads.load() > 0);
    REQUIRE(next.load() > 2);
    REQUIRE(torn.load() == 0);
    REQUIRE((md.seq.load() & 1) == 0);
}
