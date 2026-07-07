/*
 * 2026 Hvate
 * All rights reserved.
 *
 * td_rander_t — Ts 压测用 synthetic Td：PLC_ORD 即时合成 ORD_STS 链，不读行情。
 * 职责：
 * - send(PLC_ORD)：NEW → ACCEPT → FILLED 或 CANCEL；uniform(0,1)>=pass_ 时走撤单路径
 * - 忽略 ABT_ORD / QUE_ORD（无真实柜台查询与撤单语义）
 * - seed 控制随机可复现；pass_=1 恒成交、pass_=0 恒撤单
 * 线程契约：非线程安全；单 receptor 线程驱动 send（与 trade_server_t 同线程回调链）。
 * 详见 exchange/README.md §td_rander_t。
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
        /**
        * 随机成交/撤单仿真 Td：实现 sender_i，收到 PLC_ORD 后立即推送完整 ORD_STS 序列。
        * 用于 Trade Server + 策略联调时压测拒单/撤单/成交路径；mkt.Ts 对 TdRander 跳过 init_query。
        *
        * 链路：Ts PLC_ORD → send → NEW → ACCEPT → FILLED|CANCEL → Ts（同线程同步回调）。
        */
        class td_rander_t : public i::sender_i
        {
            public:
                /**
                 * @param seed 随机种子；0 则 random_device 生成非零 seed 并打日志
                 * @param pass 放行概率 [0,1]；uniform>=pass_ 时最终 CANCEL，否则 FILLED
                 */
                td_rander_t(unsigned int seed = 0, double pass = 1);
                ~td_rander_t();
                /** PLC_ORD 合成回报；ABT_ORD/QUE_ORD 直接 return。 */
                virtual void send(protobuf::msg_t& req, std::shared_ptr<i::receptor_i> receptor) override final;

            private:
                double pass_;                              // 下单放行概率 [0,1]；低于则最终 CANCEL
                std::default_random_engine engine_;        // 可复现随机源（seed 构造参数）
                std::uniform_real_distribution<> dist_;    // [0,1) 均匀分布；与 pass_ 比较
        };
    }
}
#endif
