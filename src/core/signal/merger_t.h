/*
 * 2026 Hvate
 * All rights reserved.
 *
 * merger_t — 因子批合并器：将同一 tick 内多条 PUB_SIG 链成 protobuf signal_t.more 链表再下发。
 *
 * 实现 batcher_i，start/stop 控制 merging_count_；ACK_SIG 直通，PUB_SIG 在批模式下挂到 cur_signal_->more。
 * 锁只护合并链；最后一个 stop 把整条链换出来，放锁后再交给下游。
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
                /*
                 * 同 tick 多条 PUB_SIG 合并为 signal_t.more 链表再下发。
                 *
                 * @param receptor 订阅因子的策略：批结束收合并链，ACK_SIG 直通
                 */
                explicit merger_t(const std::shared_ptr<i::receptor_i>& receptor);
                ~merger_t(void);
                merger_t(const merger_t&) = delete;
                merger_t& operator = (const merger_t&) = delete;

                /* 结束批模式：最外层 stop 把合并链换出来，放锁后交给下游。 */
                virtual void stop() override;

                /* 进入批模式：merging_count_++，同 tick 多条 PUB_SIG 挂链。 */
                virtual void start() override;

                /*
                 * ACK_SIG 直通；PUB_SIG 在批模式下 append 到 cur_signal_->more，批外的 PUB_SIG 丢弃。
                 * 持锁期间不往外调（calc_t 持自己的锁发 PUB_SIG 进来）。
                 */
                virtual void recv(const protobuf::msg_t& msg) override;

            private:
                std::mutex mutex_;
                uint32_t merging_count_;                 // start/stop 嵌套计数；> 0 时 PUB_SIG 挂链不直通
                protobuf::signal_t signal_;              // 当前 tick 合并链的根节点；more 链表挂在其上
                protobuf::signal_t* cur_signal_;         // 批模式下指向链尾，下一条 PUB_SIG append 到 more；本批还没有因子时为空
                std::weak_ptr<i::receptor_i> receptor_;  // 订阅因子的策略（非 local 订阅）
        };
    }
}

#endif
