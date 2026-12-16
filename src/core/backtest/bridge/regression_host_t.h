/*
 * 2026 Hvate
 * All rights reserved.
 *
 * bridge::regression_host_t — 轻量策略宿主：内嵌模拟的 Ss / Td，feed 注入行情与因子，供 Python/外部驱动回测。
 *
 * 与 pricer::regression_t 不同，本类通过 spit/feed 字符串协议交互，不连真实 Ts/Ss 进程。
 */
#ifndef __PLOUTUS_BRIDGE_REGRESSION_HOST_T__
#define __PLOUTUS_BRIDGE_REGRESSION_HOST_T__

#include "pricer/strategy/regression_t.h"

#include <memory>
#include <string>

namespace ploutus
{
    namespace bridge
    {
        class regression_host_t
        {
            public:
                /*
                 * @param input_param 策略配置字符串（含 strategy 名等）。
                 */
                explicit regression_host_t(const std::string& input_param);
                regression_host_t(const regression_host_t&) = delete;
                regression_host_t& operator = (const regression_host_t&) = delete;
                ~regression_host_t() = default;

                /* 取出最近一笔下单请求的序列化内容，并清空缓冲区。 */
                std::string take_serialized_order();

                /* 兼容使用旧接口名的回测调用方。 */
                std::string spit();

                /*
                 * 注入 protobuf 序列化消息；type 为 msg_t 枚举。
                 * 副作用：strategy_->recv() 驱动 pricer regression 逻辑。
                 */
                void feed(int type, const std::string& buffer);

                /* 委托 strategy_->is_stop()。 */
                bool is_stop();

                /* 委托 strategy_（pricer regression_t）get_pnl()。 */
                double get_pnl();

            private:
                template <typename Message>
                void forward_serialized_report(int type, const std::string& buffer)
                {
                    Message payload;
                    payload.ParseFromString(buffer);
                    protobuf::msg_t report = {decltype(protobuf::msg_t::type)(type), &payload};
                    strategy_->recv(report);
                }

            private:
                class injected_market_feed_t;
                class simulated_order_gateway_t;
                using strategy_t = pricer::strategy::regression_t;

            private:
                std::shared_ptr<simulated_order_gateway_t> order_gateway_; // 模拟的 Ts：feed 注入 ORD_STS
                std::shared_ptr<injected_market_feed_t> market_feed_;      // 模拟的 Ss：feed 注入 PUB_MKT / PUB_SIG
                std::shared_ptr<strategy_t> strategy_;                     // 实际 pricer::regression_t 策略实例
        };
    }
}

#endif
