/*
 * 2026 Hvate
 * All rights reserved.
 *
 * md_dispatch_options_t — 柜台行情分发线程的配置：几个线程、绑哪些核、没活时怎么等。
 */
#ifndef __PLOUTUS_EXCHANGE_MD_DISPATCH_OPTIONS_T__
#define __PLOUTUS_EXCHANGE_MD_DISPATCH_OPTIONS_T__

#include <cstddef>
#include <cstdint>
#include <vector>

namespace ploutus
{
    namespace exchange
    {
        /*
         * 柜台回调线程把每条 tick 按合约交给固定的分发线程（每个分发线程一条 SPSC 无锁队列），
         * 分发线程转成 market_data_t 后推给订阅者。
         *
         * 要交接最快：threads 设 1～2，worker_affinity 和 host_affinity 都配成独占的隔离核，spin_us 设 -1。
         * spin_us 小于 0 时每个分发线程都占满一个核，没配 worker_affinity 时会打 WARN。
         */
        struct md_dispatch_options_t
        {
            size_t threads = 0;                     // 分发线程数，0 = 按 CPU 核数
            std::vector<uint32_t> host_affinity;    // 柜台回调线程绑的核；空 = 从可用的核里自动挑第一个
            std::vector<uint32_t> worker_affinity;  // 分发线程绑的核；空 = 自动用其余的核
            int64_t spin_us = 0;                    // 分发线程没活时先忙等多少微秒再睡；0 = 马上睡，小于 0 = 一直忙等
        };
    }
}

#endif
