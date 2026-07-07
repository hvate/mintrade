/*
 * 2026 Hvate
 * All rights reserved.
 *
 * calc_t — 单因子计算节点：订阅行情与依赖因子，驱动 algorithm_* 输出 PUB_SIG。
 *
 * 在 Signal Server 内：SUB_SYM/SUB_SIG → recv → algorithm::process → 就绪后向下游 receptor 广播。
 * 支持多 receptor 扇出（add/del）；imp_t 管理依赖就绪状态机（kDepReady/kMktReady）。
 */
#ifndef __PLOUTUS_SIGNAL_CALC_T__
#define __PLOUTUS_SIGNAL_CALC_T__

#include "ploutus/interface/receptor_i.h"

#include <set>
#include <memory>
#include <string>

namespace ploutus
{
    namespace signal
    {
        /** 每个 signals.conf 因子名对应一个 calc_t 实例；持有 algorithm_i 与下游 receptor 列表。 */
        class calc_t final : public ploutus::i::receptor_i
        {
            public:
                /**
                 * 按 signal_name 构造 algorithm_* 与 signal_t 模板；
                 * 无 dep 的因子构造即 kDepReady。
                */
                explicit calc_t(const std::string& signal_name);
                ~calc_t(void);
                calc_t(const calc_t&) = delete;
                calc_t& operator = (const calc_t&) = delete;

                /** 无下游 receptor 且可安全回收时为 true。 */
                bool empty();

                /**
                 * 登记下游并发送 ACK_SIG（若未 kError）。
                 * 副作用：receptor 列表 +1，可能立即 ACK。
                */
                void add(const std::shared_ptr<i::receptor_i>& receptor);

                /**
                 * 消息入口：ACK_MKT 更新订阅态；PUB_MKT 驱动 algorithm::process，
                 * is_ready 后写 signal_t 并向所有 receptor 广播 PUB_SIG。
                */
                virtual void recv(const protobuf::msg_t& msg) override final;

                /** 批量移除 receptor；空时 calc 可被 signal_server 回收。 */
                void del(const std::set<std::shared_ptr<i::receptor_i>>& receptors);

            private:
                class imp_t;
                std::unique_ptr<imp_t> imp_;
        };
    }
}

#endif
