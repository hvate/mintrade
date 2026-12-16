/*
 * 2026 Hvate
 * All rights reserved.
 *
 * market_data_t — 跨层共享的原生行情快照类型（header-only）。
 *
 * 放在 types/ 而非 signal/：trade 与 exchange 都持有该类型，
 * 若留在 signal/ 会造成底层模块反向依赖服务层。
 *
 * 一致性：各字段是独立的 atomic，逐字段读只保证单个字段不撕裂。写端（md_cacher_t 等）把整条 tick
 * 包在 begin_update / end_update 之间，seq 为奇数表示正在写；跨线程要读整条 tick（买卖价、
 * 时间戳要配套）时用 snapshot() / copy_from()，它们按 seqlock 重试直到读到同一版本。
 * 所有 seq 与字段访问都用 seq_cst（不用 fence，TSan 能检查）：x86 上读是普通 load，写端本来就是逐字段 seq_cst 赋值。
 */
#ifndef __PLOUTUS_TYPES_MARKET_DATA_T__
#define __PLOUTUS_TYPES_MARKET_DATA_T__

#include <cmath>
#include <atomic>
#include <limits>
#include <string>
#include <cstddef>
#include <cstdint>
#include <thread>

namespace ploutus
{
    namespace types
    {
        /*
         * 涨跌停价是否可用：都大于 0、涨停不低于跌停。
         * CTP 用 DBL_MAX 表示「无此价」，NaN / inf 同样不算（比较对 NaN 恒为假）。
         */
        inline bool valid_price_limits(const double max_price, const double min_price) noexcept
        {
            return min_price > 0.0 && max_price >= min_price && max_price < std::numeric_limits<double>::max();
        }

        /* market_data_t 的普通值拷贝：一次 snapshot() 读出的整条 tick。 */
        struct market_snapshot_t
        {
            static constexpr std::size_t k_depth = 16;

            struct
            {
                uint64_t exchange = 0;
                uint64_t dataserver = 0;
            } timestamps;

            double lastprice = 0.0;
            int64_t volume = 0;
            double turnover = 0.0;
            int64_t openinterest = 0;

            struct
            {
                double price = 0.0;
                int64_t volume = 0;
            } bid[k_depth], ask[k_depth];

            double max_price = 0.0;
            double min_price = 0.0;
            double open_price = NAN;
            double lowest_price = NAN;
            double highest_price = NAN;
        };

        struct market_data_t
        {
            market_data_t() 
              : timestamps{}, lastprice{0.0}, volume{0}, turnover{0.0}, openinterest{0}, bid{}, ask{}, 
                max_price{0.0}, min_price{0.0}, open_price{NAN}, lowest_price{NAN}, highest_price{NAN}, is_accept{false}
            {
            }

            std::string contract;

            struct
            {
                std::atomic<uint64_t> exchange;
                std::atomic<uint64_t> dataserver;
            } timestamps;

            std::atomic<double> lastprice;
            std::atomic<int64_t> volume;
            std::atomic<double> turnover;
            std::atomic<int64_t> openinterest;

            struct
            {
                std::atomic<double> price;
                std::atomic<int64_t> volume;
            } bid[market_snapshot_t::k_depth], ask[market_snapshot_t::k_depth];

            std::atomic<double> max_price;
            std::atomic<double> min_price;
            std::atomic<double> open_price;
            std::atomic<double> lowest_price;
            std::atomic<double> highest_price;
            bool is_accept;

            // seqlock 版本号：偶数为稳定，奇数为正在写
            std::atomic<uint64_t> seq{0};

            /* 开始写一条 tick。多个写端时后来者等前一个写完。 */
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

            /* 一致地读出整条 tick；写端正在写时重试。 */
            market_snapshot_t snapshot() const noexcept
            {
                market_snapshot_t out;
                snapshot(out);
                return out;
            }

            /* 同上，直接写进调用方的缓冲（如策略引擎的队列格子），省一次整条 tick 的拷贝。 */
            void snapshot(market_snapshot_t& out) const noexcept
            {
                for (;;)
                {
                    const uint64_t before = seq.load();
                    if (before & 1)
                    {
                        std::this_thread::yield();
                        continue;
                    }

                    out.timestamps.exchange = timestamps.exchange.load();
                    out.timestamps.dataserver = timestamps.dataserver.load();
                    out.lastprice = lastprice.load();
                    out.volume = volume.load();
                    out.turnover = turnover.load();
                    out.openinterest = openinterest.load();
                    for (std::size_t i = 0; i < market_snapshot_t::k_depth; ++i)
                    {
                        out.bid[i].price = bid[i].price.load();
                        out.bid[i].volume = bid[i].volume.load();
                        out.ask[i].price = ask[i].price.load();
                        out.ask[i].volume = ask[i].volume.load();
                    }
                    out.max_price = max_price.load();
                    out.min_price = min_price.load();
                    out.open_price = open_price.load();
                    out.lowest_price = lowest_price.load();
                    out.highest_price = highest_price.load();

                    // 读到的任一字段若来自之后的写，seq 必已变化（seq_cst 全序保证）
                    if (seq.load() == before) return;
                }
            }

            /* 把一份快照作为一条 tick 写入（contract / is_accept 不动）。 */
            void assign(const market_snapshot_t& in) noexcept
            {
                begin_update();
                timestamps.exchange.store(in.timestamps.exchange);
                timestamps.dataserver.store(in.timestamps.dataserver);
                lastprice.store(in.lastprice);
                volume.store(in.volume);
                turnover.store(in.turnover);
                openinterest.store(in.openinterest);
                for (std::size_t i = 0; i < market_snapshot_t::k_depth; ++i)
                {
                    bid[i].price.store(in.bid[i].price);
                    bid[i].volume.store(in.bid[i].volume);
                    ask[i].price.store(in.ask[i].price);
                    ask[i].volume.store(in.ask[i].volume);
                }
                max_price.store(in.max_price);
                min_price.store(in.min_price);
                open_price.store(in.open_price);
                lowest_price.store(in.lowest_price);
                highest_price.store(in.highest_price);
                end_update();
            }

            /* 从另一份共享行情一致地拷贝整条 tick（contract / is_accept 不动）。 */
            void copy_from(const market_data_t& src) noexcept
            {
                assign(src.snapshot());
            }
        };

        /* 写端用：作用域内的字段写算作同一条 tick。 */
        class market_data_update_t
        {
            public:
                explicit market_data_update_t(market_data_t& md) noexcept : md_(md) { md_.begin_update(); }
                ~market_data_update_t() { md_.end_update(); }
                market_data_update_t(const market_data_update_t&) = delete;
                market_data_update_t& operator = (const market_data_update_t&) = delete;

            private:
                market_data_t& md_;
        };
    } // namespace types
} // namespace ploutus

#endif
