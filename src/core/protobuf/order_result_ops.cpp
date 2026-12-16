/*
 * 2026 Hvate
 * All rights reserved.
 *
 * order_result_ops 实现 — 初始化、累加成交（含成交均价）、累加撤单、强制终结，每次改动后按剩余量刷新状态和终结标志。
 */

#include "order_result_ops.h"

namespace ploutus
{
    namespace protobuf
    {
        namespace
        {
            void refresh_status(order_result_t& result)
            {
                result.set_done(false);
                result.set_status(order_result_t::PARTIAL);

                if (result.remain_volume() != 0) return;

                result.set_done(true);
                if (result.filled_volume() == result.target_vo())
                {
                    result.set_status(order_result_t::FILLED);
                }
                else if (result.cancel_volume() == result.target_vo())
                {
                    result.set_status(order_result_t::CANCEL);
                }
            }
        }

        void init_order_result(order_result_t& result, const place_order_t& order, uint64_t local_id,
                               uint64_t timestamp, const std::string& exchange_id)
        {
            result.set_done(false);
            result.set_filled_volume(0);
            result.set_cancel_volume(0);
            result.set_avg_filled_px(0.0);
            result.set_target_px(order.price());
            result.set_target_vo(order.volume());
            result.set_contract(order.contract());
            result.set_remain_volume(order.volume());
            result.set_direction(order.direction());
            result.set_time_condition(order.time_condition());
            result.set_status(order_result_t::NEW);
            result.set_logical_id(order.logical_id());
            result.set_local_id(local_id);
            result.set_timestamp(timestamp);
            result.set_exchange_id(exchange_id);
        }

        void apply_fill(order_result_t& result, double price, int64_t volume)
        {
            result.set_price(price);
            result.set_volume(volume);
            result.set_cancel(0);
            const double total_price = result.avg_filled_px() * result.filled_volume() + price * volume;
            result.set_remain_volume(result.remain_volume() - volume);
            result.set_filled_volume(result.filled_volume() + volume);
            result.set_avg_filled_px(result.filled_volume() == 0 ? 0.0 : total_price / result.filled_volume());
            refresh_status(result);
        }

        void apply_cancel(order_result_t& result, int64_t volume)
        {
            result.set_price(0.0);
            result.set_volume(0);
            result.set_cancel(volume);
            result.set_remain_volume(result.remain_volume() - volume);
            result.set_cancel_volume(result.cancel_volume() + volume);
            refresh_status(result);
        }

        void force_done(order_result_t& result)
        {
            if (!result.done()) apply_cancel(result, result.remain_volume());
        }
    }
}
