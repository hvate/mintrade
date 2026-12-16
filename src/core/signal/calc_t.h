/*
 * 2026 Hvate
 * All rights reserved.
 *
 * calc_t — 单因子计算节点：订阅行情与依赖因子，驱动 algorithm_* 输出 PUB_SIG。
 *
 * 在 Ss 内：SUB_SYM/SUB_SIG → recv → algorithm::process → 就绪后向下游 receptor 广播。
 * 支持多 receptor 扇出（add/del）；imp_t 管理就绪状态机（kSrcReady/kDepReady/kError）。
 *
 * 锁：imp 的 mutex_ 护状态、算法与下游表。PUB_SIG 在锁里交给下游（merger / cacher 收到只改自己的缓存，
 * 不再往外调）；ACK_SIG 一律放锁后交付，策略在 ACK 回调里再订阅、退订不会撞上这把锁。
 */
#ifndef __PLOUTUS_SIGNAL_CALC_T__
#define __PLOUTUS_SIGNAL_CALC_T__

#include "ack_state_t.h"
#include "ploutus/interface/receptor_i.h"

#include <set>
#include <memory>
#include <string>

namespace ploutus
{
    namespace signal
    {
        /* 每个 signals.conf 因子名对应一个 calc_t 实例；持有 algorithm_i 与下游 receptor 列表。 */
        class calc_t final : public ploutus::i::receptor_i
        {
            public:
                /*
                 * 按 signal_name 构造 algorithm_* 与 signal_t 模板；
                 * 无 dep 的因子构造即 kDepReady。
                 */
                explicit calc_t(const std::string& signal_name);
                ~calc_t(void);
                calc_t(const calc_t&) = delete;
                calc_t& operator = (const calc_t&) = delete;

                /* 无下游 receptor 且可安全回收时为 true。 */
                bool empty();

                /* 行情订阅被拒过（之后不再计算、不再接受订阅者）。 */
                bool erred();

                /*
                 * 登记下游，只改账本、不回调；同一个 receptor 只登记一次。
                 * @param receptor 下游（merger 或 cacher）
                 * @return 已就绪 kAccepted、已出错 kRejected：调用方放锁后把 ACK_SIG 交给 receptor；
                 *         kPending 表示行情 ACK 齐了由本节点统一回
                 */
                ack_state_t add(const std::shared_ptr<i::receptor_i>& receptor);

                /*
                 * 消息入口：ACK_MKT 更新订阅态；PUB_MKT 驱动 algorithm::process，
                 * is_ready 后写 signal_t 并向所有 receptor 广播 PUB_SIG。
                 */
                virtual void recv(const protobuf::msg_t& msg) override final;

                /* 批量移除 receptor；空时 calc 可被 signal_server 回收。 */
                void del(const std::set<std::shared_ptr<i::receptor_i>>& receptors);

            private:
                class imp_t;
                std::unique_ptr<imp_t> imp_;
        };
    }
}

#endif
