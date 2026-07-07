/*
 * 2026 Hvate
 * All rights reserved.
 *
 * bridge::regression_t — 轻量策略宿主：内嵌 mock Ss/Td，feed 注入行情与因子，供 Python/外部驱动回测。
 *
 * 与 pricer::regression_t 不同，本类通过 spit/feed 字符串协议交互，不连真实 Ts/Ss 进程。
 */
#ifndef __PLOUTUS_BRIDGE_REGRESSION_T__
#define __PLOUTUS_BRIDGE_REGRESSION_T__

#include "pricer/strategy/regression_t.h"

#include <memory>
#include <string>

namespace ploutus
{
    namespace bridge
    {
        class regression_t
        {
            public:
                /** @param input_param 策略配置字符串（含 strategy 名等）。 */
                explicit regression_t(const std::string& input_param);
                regression_t(const regression_t&) = delete;
                regression_t& operator = (const regression_t&) = delete;
                ~regression_t() = default;

                /** 导出策略状态字符串（PnL、持仓等），供 Python 读取。 */
                std::string spit();

                /**
                 * 注入 protobuf 序列化消息；type 为 msg_t 枚举。
                 * 副作用：core_->recv() 驱动 pricer regression 逻辑。
                */
                void feed(int type, const std::string& buffer);

                /** 委托 core_->is_stop()。 */
                bool is_stop();

                /** 委托 core_（pricer regression_t）get_pnl()。 */
                double get_pnl();

            private:
                template <typename P>
                void core_feed(int type, const std::string& buffer)
                {
                    P p;
                    p.ParseFromString(buffer);
                    protobuf::msg_t pub = {decltype(protobuf::msg_t::type)(type), &p};
                    core_->recv(pub);
                }

            private:
                class td_t;
                class ss_t;
                using core_t = pricer::strategy::regression_t;

            private:
                std::shared_ptr<td_t> td_;     // mock Trade Server；feed 注入 ORD_STS
                std::shared_ptr<ss_t> ss_;     // mock Signal Server；feed 注入 PUB_MKT/PUB_SIG
                std::shared_ptr<core_t> core_; // 实际 pricer::regression_t 策略实例
        };
    }
}

#endif
