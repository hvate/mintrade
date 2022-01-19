/* 2016 Zhenyu Wu
 * All rights reserved.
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
                order_handler_i(
                        const std::shared_ptr<order_handler_i> & decoratee);
                virtual ~order_handler_i();

                bool place_order(
                        protobuf::place_order_t & order,
                        protobuf::order_result_t & result);
                void on_result(
                        protobuf::order_result_t & result);
                virtual void on_position(
                        const protobuf::query_position_t &pos);
                virtual void on_capital(
                        const protobuf::query_customercapital_t &cap);
            private:
                virtual bool pre_place_order(
                        protobuf::place_order_t & order,
                        protobuf::order_result_t & result) = 0;
                virtual bool post_place_order(
                        protobuf::place_order_t & order,
                        protobuf::order_result_t & result,
                        const bool success) = 0;
                virtual void pre_on_result(
                        protobuf::order_result_t & result) = 0;
                virtual void post_on_result(
                        protobuf::order_result_t & result) = 0;
            private:
                std::shared_ptr<order_handler_i> decoratee_;
        };
    }
}

#endif

