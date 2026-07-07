/*
 * 2026 Hvate
 * All rights reserved.
 *
 * self_trade_checker_t — 自成交防护：同合约买卖挂单在相同价位时拒单或撤冲突单。
 *
 * 装饰 order_handler_i，按合约维护 bid/ask 价位簿；pre_place_order 检测交叉，post_on_result 释放价位。
 */
#ifndef __PLOUTUS_OMS_SELF_TRADE_CHECKER_T__
#define __PLOUTUS_OMS_SELF_TRADE_CHECKER_T__

#include "order_handler_i.h"

#include <map>
#include <mutex>
#include <memory>

namespace ploutus
{
    namespace trade
    {
        class self_trade_checker_t final : public order_handler_i
        {
            public:
                ~self_trade_checker_t(void);
                self_trade_checker_t(const self_trade_checker_t&) = delete;
                self_trade_checker_t& operator = (const self_trade_checker_t&) = delete;
                /** 工厂：包装 decoratee，无 decoratee 时链末端为空。 */
                static std::shared_ptr<self_trade_checker_t> new_self_trade_checker(const std::shared_ptr<order_handler_i>& handler = std::shared_ptr<order_handler_i>());

            private:
                /** 回报前更新在途价位簿。 */
                virtual void pre_on_result(protobuf::order_result_t& result) override;
                /** 终态回报后从价位簿移除。 */
                virtual void post_on_result(protobuf::order_result_t& result) override;
                explicit self_trade_checker_t(const std::shared_ptr<order_handler_i>& handler);
                /** 检测同合约买卖价位交叉；冲突则拒单或撤对侧。 */
                virtual bool pre_place_order(protobuf::place_order_t& order, protobuf::order_result_t& result) override;
                /** 拒单时释放 pre 阶段占用的价位簿。 */
                virtual bool post_place_order(protobuf::place_order_t& order, protobuf::order_result_t& result, const bool success) override;

            private:
                class impl_t;
                std::unique_ptr<impl_t> m_impl;
        };
    }
}

#endif
