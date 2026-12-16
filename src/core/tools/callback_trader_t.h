/*
 * 2026 Hvate
 * All rights reserved.
 *
 * callback_trader_t — 交易的 C 回调封装：下单、批量下单、撤单（按 local_id 或柜台单号）、查询，
 * 回报和查询结果序列化成 protobuf 字节交给回调函数（供 Python 等非 C++ 宿主使用）。
 */
#ifndef __PLOUTUS_PRICER_CALLBACK_TRADER_T__
#define __PLOUTUS_PRICER_CALLBACK_TRADER_T__

#include "protobuf/order_t.pb.h"
#include "ploutus/protobuf/msg_t.h"
#include "ploutus/interface/sender_i.h"
#include "ploutus/interface/receptor_i.h"

#include <mutex>
#include <atomic>
#include <string>
#include <shared_mutex>

using ploutus::protobuf::place_order_t;
using ploutus::protobuf::place_order_t_direction_t;
using ploutus::protobuf::place_order_t_time_condition_t;
using ploutus::protobuf::place_order_t_operation_type_t;

namespace ploutus
{
    namespace pricer
    {
        class callback_trader_t : public i::receptor_i, public std::enable_shared_from_this<callback_trader_t>
        {
            public:
                callback_trader_t(std::shared_ptr<ploutus::i::sender_i> trader, void (*callback)(uint32_t, const char*, size_t));
                ~callback_trader_t(void);
                callback_trader_t(const callback_trader_t&) = delete;
                callback_trader_t& operator = (const callback_trader_t&) = delete;

                void kill();
                void place_order(
                    const std::string& contract,
                    double price,
                    int64_t volume,
                    place_order_t_direction_t direction,
                    place_order_t_time_condition_t time_condition,
                    place_order_t_operation_type_t type = place_order_t::NORMAL,
                    int logical_id = -1);

                void batch_place_order(
                    int n,
                    const char* contract_list[],
                    double* price_list,
                    int64_t* volume_list,
                    place_order_t_direction_t* direction_list,
                    place_order_t_time_condition_t* time_condition_list,
                    place_order_t_operation_type_t* type_list,
                    int32_t* logical_id_list);

                void cancel_order(uint64_t local_id);
                void cancel_order(const std::string& exch_id);
                void query_order(const std::string& query_str, const int kind);

            private:
                std::shared_timed_mutex mutex_;
                std::shared_ptr<ploutus::i::sender_i> trader_;

            private:
                void (*callback_)(uint32_t, const char*, size_t);
                virtual void recv(const protobuf::msg_t& msg) override final;
        };
    }
}
#endif
