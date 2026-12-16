/*
 * 2026 Hvate
 * All rights reserved.
 *
 * signal_t — local 订阅（is_local）时策略侧共享的因子缓存：cacher_t 写，策略从任意线程读。
 *
 * 一致性：value / time / local_time 各自是 atomic，逐字段读只保证单个字段不撕裂。cacher_t 把一次 PUB_SIG
 * 包在 begin_update / end_update 之间，跨线程要 value 与时间戳配套时用 snapshot()，按 seqlock 重试直到读到同一版本
 * （与 types::market_data_t 同一套做法）。
 * name / contract / is_accept 在 ACK_SIG 时写好，之后不再改；contract 是因子本合约（port），有 dep 的因子
 * 也不随触发的那条 tick 变（逐 tick 的触发合约见非 local 订阅的 protobuf::signal_t）。
 */
#ifndef __PLOUTUS_SIGNAL_SIGNAL_T__
#define __PLOUTUS_SIGNAL_SIGNAL_T__

#include <atomic>
#include <thread>
#include <string>
#include <cstdint>

namespace ploutus
{
    namespace signal
    {
        /* signal_t 的普通值拷贝：一次 snapshot() 读出的配套数值。 */
        struct signal_snapshot_t
        {
            double value;         // 因子值
            uint64_t time;        // 触发 tick 的交易所时间（纳秒）
            uint64_t local_time;  // 触发 tick 的本地接收时间（纳秒）
        };

        struct signal_t
        {
            std::string name;                 // 因子名；ACK_SIG 时写
            std::atomic<double> value;        // 最新因子值
            std::atomic<uint64_t> time;       // 最新因子对应 tick 的交易所时间（纳秒）
            std::atomic<uint64_t> local_time; // 最新因子对应 tick 的本地接收时间（纳秒）
            std::string contract;             // 因子本合约（port）；ACK_SIG 时写
            bool is_accept;                   // 订阅是否成功；ACK_SIG 时写

            // seqlock 版本号：偶数为稳定，奇数为正在写
            std::atomic<uint64_t> seq{0};

            /* 开始写一次 PUB_SIG。多个写端时后来者等前一个写完。 */
            void begin_update() noexcept
            {
                uint64_t current = seq.load();
                for (;;)
                {
                    if ((current & 1) == 0 && seq.compare_exchange_weak(current, current + 1)) break;

                    if (current & 1)
                    {
                        std::this_thread::yield();
                        current = seq.load();
                    }
                }
            }

            /* 结束写：seq 回到偶数。 */
            void end_update() noexcept
            {
                seq.fetch_add(1);
            }

            /* 一致地读出 value / time / local_time；写端正在写时重试。 */
            signal_snapshot_t snapshot() const noexcept
            {
                for (;;)
                {
                    const uint64_t before = seq.load();
                    if (before & 1)
                    {
                        std::this_thread::yield();
                        continue;
                    }

                    signal_snapshot_t out{ value.load(), time.load(), local_time.load() };
                    // 读到的任一字段若来自之后的写，seq 必已变化（seq_cst 全序保证）
                    if (seq.load() == before) return out;
                }
            }
        };
    }
}

#endif
