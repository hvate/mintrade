/*
 * Copyright 2018 Yan Yun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Zhenyu Wu
 */
#ifndef __PLOUTUS_PROTOBUF_ORDER_RESULT_OP_T__
#define __PLOUTUS_PROTOBUF_ORDER_RESULT_OP_T__

#include "../protobuf/order_t.pb.h"

namespace ploutus
{
    namespace protobuf
    {
        class order_result_op_t: public order_result_t
        {
            public:
                order_result_op_t() = default;
                order_result_op_t(const order_result_op_t &) = default;
                order_result_op_t & operator =(const order_result_op_t &) = default;
                ~order_result_op_t() = default;
                void init(
                        const place_order_t & order,
                        uint64_t local_id = 0,
                        uint64_t timestamp = 0,
                        const std::string & exchange_id = "");
                void update(double price, int64_t volume);
                void cancel(int64_t volume);
                void force_done();
            private:
                void update_trade_status(void);
        };
    }
}


#endif

