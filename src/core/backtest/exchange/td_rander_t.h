/*
 * 2026 Hvate
 * All rights reserved.
 *
 * td_rander_t — Ts 压测用 synthetic Td：PLC_ORD 即时合成 ORD_STS 链，不读行情。
 * 职责：
 * - send(PLC_ORD)：NEW → ACCEPT → FILLED / CANCEL，或 NEW → REJECT；每单抽 u=uniform[0,1)，
 *   u<reject_ 拒单，否则 u>=pass_ 撤单，其余成交
 * - 忽略 ABT_ORD / QUE_ORD（无真实柜台查询与撤单语义）
 * - seed 控制随机可复现；pass_=1 恒成交、pass_=0 恒撤单；reject_ 默认 0（不拒单），reject_=1 恒拒单
 * 线程契约：非线程安全；回测/压测由调用方串行驱动 send。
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
         * 链路：Ts PLC_ORD → send → NEW → ACCEPT → FILLED|CANCEL，或 NEW → REJECT → Ts（同线程同步回调）。
         */
        class td_rander_t : public i::sender_i
        {
            public:
                /**
                 * @param seed 随机种子；0 则 random_device 生成非零 seed 并打日志
                 * @param pass 放行概率 [0,1]；未被拒单时 uniform>=pass_ 最终 CANCEL，否则 FILLED
                 * @param reject 拒单概率 [0,1]；uniform<reject_ 时 NEW 之后直接 REJECT（整单作撤）。
                 *               与 pass 共用同一次抽样，所以成交概率是 max(0, pass - reject)
                 */
                td_rander_t(unsigned int seed = 0, double pass = 1, double reject = 0);
                ~td_rander_t();
                /** PLC_ORD 合成回报；ABT_ORD/QUE_ORD 直接 return。 */
                virtual void send(protobuf::msg_t& req, std::shared_ptr<i::receptor_i> receptor) override final;

            private:
                double pass_;                              // 下单放行概率 [0,1]；低于则最终 CANCEL
                double reject_;                            // 拒单概率 [0,1]；默认 0
                std::default_random_engine engine_;        // 可复现随机源（seed 构造参数）
                std::uniform_real_distribution<> dist_;    // [0,1) 均匀分布；与 pass_ 比较
        };
    }
}
#endif
