/*
 * 2026 Hvate
 * All rights reserved.
 *
 * cacher_t / md_cacher_t — 订阅确认与最新值缓存：ACK 时回填原生 signal_t/market_data_t 再转发。
 *
 * 配合 pinger_t 在链路探测中携带最近因子值或行情快照；PUB_* 更新缓存字段后透传下游。
 */
#ifndef __PLOUTUS_SIGNAL_CACHER_T__
#define __PLOUTUS_SIGNAL_CACHER_T__

#include "signal_t.h"
#include "pinger_t.h"
#include "types/market_data_t.h"
#include "ploutus/interface/receptor_i.h"

#include <mutex>
#include <atomic>
#include <memory>

namespace ploutus
{
    namespace signal
    {
        class cacher_t final : public i::receptor_i
        {
            public:
                /*
                 * 因子 ACK 缓存：ACK_SIG 写 name / contract / is_accept 后把 signal_ 交给策略；
                 * PUB_SIG 按 seqlock 更新 value / time / local_time，配合 pinger_t::bingo 在批结束时提醒策略。
                 * PUB_SIG 由 calc_t 持锁送进来，这里不往外调。
                 */
                cacher_t(const std::shared_ptr<i::receptor_i>& receptor, const std::shared_ptr<pinger_t>& pinger);
                ~cacher_t(void);
                cacher_t(const cacher_t&) = delete;
                cacher_t& operator = (const cacher_t&) = delete;

                /* ACK_SIG 回填后转发策略；PUB_SIG 只更新 signal_ 缓存并 bingo，由 pinger 在批结束时通知策略。 */
                virtual void recv(const protobuf::msg_t& msg) override;

            private:
                signal_t signal_;                        // 最近一条 PUB_SIG 快照；策略持有其指针跨线程读
                std::shared_ptr<pinger_t> pinger_;       // 配对 batcher；stop/bingo 触发空 PUB_SIG 刷新缓存
                std::weak_ptr<i::receptor_i> receptor_;  // 下游策略或更外层包装；ACK 回填后转发
        };

        /*
         * 行情 ACK 缓存：PUB_MKT 更新 md_，ACK_MKT 用缓存快照回填再转发策略。
         * 与 cacher_t 对称，用于 signal_server get_mcacher 包装 SUB_SYM 路径。
         */
        class md_cacher_t final : public i::receptor_i
        {
            public:
                md_cacher_t(const std::shared_ptr<i::receptor_i>& receptor, const std::shared_ptr<pinger_t>& pinger);
                ~md_cacher_t(void);
                md_cacher_t(const md_cacher_t&) = delete;
                md_cacher_t& operator = (const md_cacher_t&) = delete;

                /* PUB_MKT 更新 md_；ACK_MKT 用缓存转发。 */
                virtual void recv(const protobuf::msg_t& msg) override;

            private:
                std::shared_ptr<pinger_t> pinger_;      // 与 cacher_t 对称，批结束可触发刷新
                std::weak_ptr<i::receptor_i> receptor_; // 策略 receptor；ACK_MKT 回填后转发
                types::market_data_t md_;               // 最近 PUB_MKT 快照；ACK_MKT 用其字段回填
                size_t bid_depth_ = 0;                  // 上一条 PUB_MKT 写入的买 / 卖档位数（只在行情线程读写）
                size_t ask_depth_ = 0;
        };
    }
}

#endif
