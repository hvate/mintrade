/*
 * 2026 Hvate
 * All rights reserved.
 *
 * order_result_ops — 维护 order_result_t 累计状态的辅助函数。
 *
 * protobuf 生成的消息类是 final，不能派生；这些函数直接操作 order_result_t。
 */
#ifndef __PLOUTUS_PROTOBUF_ORDER_RESULT_OPS__
#define __PLOUTUS_PROTOBUF_ORDER_RESULT_OPS__

#include "protobuf/order_t.pb.h"

#include <cstdint>
#include <string>

namespace ploutus
{
    namespace protobuf
    {
        /* 按下单请求初始化回报：状态 NEW、剩余量 = 目标量、累计量清零。 */
        void init_order_result(order_result_t& result, const place_order_t& order, uint64_t local_id = 0,
                               uint64_t timestamp = 0, const std::string& exchange_id = "");

        /* 记一笔成交：更新本次 price/volume、剩余量、累计成交量与均价，并刷新状态。 */
        void apply_fill(order_result_t& result, double price, int64_t volume);

        /* 记一笔撤单：更新本次 cancel、剩余量与累计撤单量，并刷新状态。 */
        void apply_cancel(order_result_t& result, int64_t volume);

        /* 未终态时把剩余量全部记为撤单，使订单进入终态。 */
        void force_done(order_result_t& result);
    }
}
#endif
