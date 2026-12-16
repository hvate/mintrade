/*
 * 2026 Hvate
 * All rights reserved.
 *
 * log_throttle_t — 同一类日志按键限频：每个键第一条照打，之后在 interval 内的都压掉、只计数，
 * 过了 interval 的下一条照打并带出压掉的条数。用于拒单这类会每个 tick 重复的日志。
 *   - 压掉的条数只在该键的下一条日志里带出；之后再没有同类日志时不另行补打。
 *   - 不加锁：只在一个线程上用（如 Ts 工作线程），或由调用方加锁。
 *   - 键的个数随调用方的组合增长（如 合约 × 拒单原因），不清理，键要选有界的。
 */
#ifndef __PLOUTUS_LOG_LOG_THROTTLE_T__
#define __PLOUTUS_LOG_LOG_THROTTLE_T__

#include <map>
#include <chrono>
#include <cstdint>

namespace ploutus
{
    namespace log
    {
        template <typename Key>
        class log_throttle_t
        {
            public:
                using clock_t = std::chrono::steady_clock;

                explicit log_throttle_t(const clock_t::duration interval)
                  : interval_(interval)
                {
                }

                /* 这条该不该打。该打时 suppressed 给出这个键上一条打出之后压掉的条数，并清零重新计。 */
                bool allow(const Key& key, const clock_t::time_point now, uint64_t& suppressed)
                {
                    const auto [it, inserted] = entries_.try_emplace(key);
                    entry_t& entry = it->second;
                    if (!inserted && now - entry.last < interval_)
                    {
                        ++entry.suppressed;
                        return false;
                    }

                    suppressed = entry.suppressed;
                    entry.suppressed = 0;
                    entry.last = now;
                    return true;
                }

            private:
                struct entry_t
                {
                    clock_t::time_point last{};
                    uint64_t suppressed = 0;
                };

                clock_t::duration interval_;
                std::map<Key, entry_t> entries_;
        };
    } // namespace log
} // namespace ploutus

#endif
