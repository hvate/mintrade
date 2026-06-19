/*
 * 2026 Hvate
 * All rights reserved.
 *
 * order_handler_i — Trade Server 装饰器链基类：place_order/on_result 模板方法 + pre/post 钩子。
 *
 * 各风控模块（order_manage、position_manage、self_trade_checker、strategy_manager）继承并串联。
 */

#ifndef __PLOUTUS_OMS_ORDER_HANDLER_I__
#define __PLOUTUS_OMS_ORDER_HANDLER_I__

#include "protobuf/order_t.pb.h"
#include "protobuf/query_t.pb.h"

#include <memory>

namespace ploutus
{
    namespace trade
    {
        class order_handler_i
        {
            public:
                /** @param decoratee 链上更靠近 Td 的内层 handler；末端可为空。 */
                order_handler_i(const std::shared_ptr<order_handler_i>& decoratee);
                virtual ~order_handler_i();

                /**
                 * 模板方法：pre_on_result → decoratee → post_on_result。
                 * 合并 FILLED/PARTIAL/CANCEL 等回报字段。
                 */
                void on_result(protobuf::order_result_t& result);

                /** 查询持仓同步；默认转发 decoratee。 */
                virtual void on_position(const protobuf::query_position_t& pos);

                /** 查询资金同步；默认转发 decoratee。 */
                virtual void on_capital(const protobuf::query_customercapital_t& cap);

                /**
                 * 模板方法：pre_place_order → decoratee → post_place_order。
                 * @return false 表示风控拒单，不转发 Td。
                 */
                bool place_order(protobuf::place_order_t& order, protobuf::order_result_t& result);

            private:
                virtual void pre_on_result(protobuf::order_result_t& result) = 0;
                virtual void post_on_result(protobuf::order_result_t& result) = 0;
                virtual bool pre_place_order(protobuf::place_order_t& order, protobuf::order_result_t& result) = 0;
                virtual bool post_place_order(protobuf::place_order_t& order, protobuf::order_result_t& result, const bool success) = 0;

            private:
                std::shared_ptr<order_handler_i> decoratee_;  // 装饰链内层；place_order/on_result 先转发再 post
        };
    }
}

#endif
