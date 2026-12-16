/*
 * 2026 Hvate
 * All rights reserved.
 *
 * pinger_t — 批结束时向 receptor 发送空 PUB_SIG 刷新（触发 cacher 下发缓存快照）。
 */
#ifndef __PLOUTUS_SIGNAL_PINGER_T__
#define __PLOUTUS_SIGNAL_PINGER_T__

#include "batcher_i.h"
#include "ploutus/interface/receptor_i.h"

#include <memory>
#include <atomic>

namespace ploutus
{
    namespace signal
    {
        class pinger_t final : public batcher_i
        {
            public:
                /*
                 * @param receptor 通常为 cacher_t，接收空 PUB_SIG 刷新。
                 */
                explicit pinger_t(const std::shared_ptr<i::receptor_i>& receptor);
                ~pinger_t(void);
                pinger_t(const pinger_t&) = delete;
                pinger_t& operator = (const pinger_t&) = delete;

                /* op_count_++；与 merger start 配对，标记批内操作。 */
                virtual void start() override;

                /*
                 * op_count_--；减至 0 且 need_ping_ 时向 receptor 发空 PUB_SIG。
                 * 副作用：cacher 用缓存快照响应策略 ACK。
                 */
                virtual void stop() override;

                /* 显式触发一次空 PUB_SIG（批结束或链路探测）。 */
                void bingo(); 

            private:
                std::atomic<bool> need_ping_;            // start 置 true；stop 减至 0 时 bingo 发空 PUB_SIG
                std::atomic<uint32_t> op_count_;         // 批内 SUB/UNS 等操作计数；与 merger start/stop 配对
                std::weak_ptr<i::receptor_i> receptor_;  // 通常为 cacher_t；接收空 PUB_SIG 下发缓存快照
        };
    }
}

#endif
