/*
 * 2026 Hvate
 * All rights reserved.
 *
 * worker_count — 行情分发线程数的取值规则（dist_thread_pool、spsc_dispatch_pool 共用）。
 */
#ifndef __PLOUTUS_UTILS_WORKER_COUNT_H__
#define __PLOUTUS_UTILS_WORKER_COUNT_H__

#include <cstddef>
#include <thread>

namespace ploutus
{
    namespace utils
    {
        /*
         * 行情工作线程数：requested > 0 按指定值；0 表示按 CPU 核数（hardware_concurrency，取不到时为 1）。
         * 行情按合约哈希固定到某个线程，因子计算（和没开事件线程的策略）也在这些线程上跑，线程数远超核数只会多切换、不会更快。
         */
        inline size_t resolve_worker_count(size_t requested)
        {
            if (requested > 0) return requested;

            const unsigned cores = std::thread::hardware_concurrency();
            return cores > 0 ? cores : 1;
        }
    }
}

#endif
