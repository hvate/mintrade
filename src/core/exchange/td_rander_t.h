/*
 * 2026 Hvate
 * All rights reserved.
 *
 * td_rander_t — 随机拒单装饰器：以 pass_ 概率拦截 PLC_ORD，立即回 ORD_STS REJECT。
 *
 * 包装真实 Td sender，用于压力测试 Ts 风控与策略拒单路径；seed 控制可复现性。
 */

#ifndef __PLOUTUS_EXCHANGE_TD_RANDER_T__
#define __PLOUTUS_EXCHANGE_TD_RANDER_T__

#include "ploutus/protobuf/msg_t.h"
#include "ploutus/interface/sender_i.h"

#include <memory>
#include <random>

namespace ploutus
{
    namespace exchange
    {
        class td_rander_t : public i::sender_i
        {
            public:
                td_rander_t(unsigned int seed = 0, double pass = 1);
                ~td_rander_t();
                virtual void send(protobuf::msg_t& req, std::shared_ptr<i::receptor_i> receptor) override final;

            private:
                double pass_;                              // 下单放行概率 [0,1]；低于则立即 REJECT
                std::default_random_engine engine_;        // 可复现随机源（seed 构造参数）
                std::uniform_real_distribution<> dist_;    // [0,1) 均匀分布；与 pass_ 比较
        };
    }
}
#endif
