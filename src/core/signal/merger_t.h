/*
 * 2026 Hvate
 * All rights reserved.
 *
 * merger_t — 因子批合并器：将同一 tick 内多条 PUB_SIG 链成 protobuf signal_t.more 链表再下发。
 *
 * 实现 batcher_i，start/stop 控制 merging_count_；ACK_SIG 直通，PUB_SIG 在批模式下挂到 cur_signal_->more。
 */
#ifndef __PLOUTUS_SIGNAL_MERGER_T__
#define __PLOUTUS_SIGNAL_MERGER_T__

#include "batcher_i.h"
#include "protobuf/signal_t.pb.h"
#include "ploutus/interface/receptor_i.h"

#include <mutex>
#include <memory>

namespace ploutus
{
    namespace signal
    {
        class merger_t final : public i::receptor_i, public batcher_i
        {
            public:
                /**
                 * 同 tick 多条 PUB_SIG 合并为 signal_t.more 链表再下发。
                 *
                 * @param receptor 批结束或直通时的下游（常为 cacher_t）
                */
                explicit merger_t(const std::shared_ptr<i::receptor_i>& receptor);
                ~merger_t(void);
                merger_t(const merger_t&) = delete;
                merger_t& operator = (const merger_t&) = delete;

                /** 结束批模式：flush 当前 more 链并 merging_count_=0。 */
                virtual void stop() override;

                /** 进入批模式：merging_count_++，同 tick 多条 PUB_SIG 挂链。 */
                virtual void start() override;

                /**
                 * ACK_SIG 直通；PUB_SIG 在批模式下 append 到 cur_signal_->more，
                 * 批关闭或首条时转发合并后的 signal_。
                */
                virtual void recv(const protobuf::msg_t& msg) override;

            private:
                std::mutex mutex_;
                uint32_t merging_count_;                   // start/stop 嵌套计数；> 0 时 PUB_SIG 挂链不直通
                protobuf::signal_t signal_;                // 当前 tick 合并链的根节点；more 链表挂在其上
                protobuf::signal_t* cur_signal_;           // 批模式下指向链尾，下一条 PUB_SIG append 到 more
                std::shared_ptr<i::receptor_i> receptor_;  // 批结束或直通时的下游（常为 cacher_t）
        };
    }
}

#endif
