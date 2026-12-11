/*
 * 2026 Hvate
 * All rights reserved.
 *
 * md_delay_monitor_t — 行情延迟统计与过期区间日志。
 * 延迟 = 本地收到时间（timestamps.dataserver，CTP 回调一进来就记）? 交易所时间（timestamps.exchange）。
 *   - 每个本地分钟打一行 INFO：笔数、p50 / p99 / 最大延迟、其中过期笔数（在下一分钟第一笔到达时打）；
 *   - 延迟超过阈值时开始一段过期区间，打一条 WARN；恢复时再打一条 WARN，带跳过笔数、最大延迟和持续时长。
 * 由 regression_t 在持策略锁时调用，本身不加锁。
 */
#ifndef __PLOUTUS_PRICER_STRATEGY_MD_DELAY_MONITOR_T__
#define __PLOUTUS_PRICER_STRATEGY_MD_DELAY_MONITOR_T__

#include "ploutus/time/utils.h"
#include "ploutus/log/logger_t.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace ploutus
{
    namespace pricer
    {
        namespace strategy
        {
            class md_delay_monitor_t
            {
                public:
                    /** 延迟（纳秒）；缺时间戳或本地早于交易所时记 0。 */
                    static uint64_t delay_of(uint64_t exchange_ns, uint64_t local_ns)
                    {
                        return (exchange_ns == 0 || local_ns <= exchange_ns) ? 0 : local_ns - exchange_ns;
                    }

                    /** 记一笔行情；stale 表示这笔已被判为过期、没交给交易模式。 */
                    void record(const std::string& tag, uint64_t exchange_ns, uint64_t local_ns, bool stale)
                    {
                        if (exchange_ns == 0 || local_ns == 0)
                        {
                            return;
                        }

                        const uint64_t minute = local_ns / k_nanos_per_minute;
                        if (minute != minute_ && !delays_ms_.empty())
                        {
                            flush_minute(tag);
                        }
                        minute_ = minute;

                        const uint64_t delay = delay_of(exchange_ns, local_ns);
                        delays_ms_.push_back(delay / k_nanos_per_ms);
                        stale_in_minute_ += stale ? 1 : 0;

                        if (stale)
                        {
                            if (stale_ticks_ == 0)
                            {
                                stale_since_ns_ = local_ns;
                                stale_max_delay_ns_ = 0;
                                PLOUTUS_LOGW("{}[md_delay] stale market data, trade logic paused: delay {} ms exchange {} local {}",
                                    tag, delay / k_nanos_per_ms, ploutus::time::nano_to_string(exchange_ns),
                                    ploutus::time::nano_to_string(local_ns));
                            }
                            ++stale_ticks_;
                            stale_max_delay_ns_ = std::max(stale_max_delay_ns_, delay);
                        }
                        else if (stale_ticks_ > 0)
                        {
                            PLOUTUS_LOGW("{}[md_delay] market data fresh again: delay {} ms, skipped {} ticks, max delay {} ms, lasted {} ms",
                                tag, delay / k_nanos_per_ms, stale_ticks_, stale_max_delay_ns_ / k_nanos_per_ms,
                                (local_ns > stale_since_ns_ ? local_ns - stale_since_ns_ : 0) / k_nanos_per_ms);
                            stale_ticks_ = 0;
                        }
                    }

                private:
                    void flush_minute(const std::string& tag)
                    {
                        const size_t n = delays_ms_.size();
                        const size_t p99_index = std::min(n - 1, n * 99 / 100);
                        std::nth_element(delays_ms_.begin(), delays_ms_.begin() + p99_index, delays_ms_.end());
                        const uint64_t p99 = delays_ms_[p99_index];
                        std::nth_element(delays_ms_.begin(), delays_ms_.begin() + n / 2, delays_ms_.end());
                        const uint64_t p50 = delays_ms_[n / 2];
                        const uint64_t max = *std::max_element(delays_ms_.begin(), delays_ms_.end());

                        PLOUTUS_LOGI("{}[md_delay] minute {} ticks {} p50 {} ms p99 {} ms max {} ms stale {}",
                            tag, ploutus::time::nano_to_string(minute_ * k_nanos_per_minute), n, p50, p99, max, stale_in_minute_);

                        delays_ms_.clear();
                        stale_in_minute_ = 0;
                    }

                    static constexpr uint64_t k_nanos_per_ms = 1000000ULL;
                    static constexpr uint64_t k_nanos_per_minute = 60ULL * 1000000000ULL;

                    uint64_t minute_ = 0;                 // 当前统计的本地分钟（local_ns / 1 分钟）
                    std::vector<uint64_t> delays_ms_;     // 本分钟各笔延迟（毫秒）
                    uint64_t stale_in_minute_ = 0;        // 本分钟过期笔数
                    uint64_t stale_ticks_ = 0;            // 当前过期区间已跳过笔数；0 表示不在过期区间
                    uint64_t stale_since_ns_ = 0;         // 当前过期区间第一笔的本地时间
                    uint64_t stale_max_delay_ns_ = 0;     // 当前过期区间的最大延迟
            };
        }
    }
}

#endif