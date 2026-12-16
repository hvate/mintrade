/*
 * 2026 Hvate
 * All rights reserved.
 *
 * callback_pricer_t — 对外 C ABI 的 Pricer 薄封装：订阅行情、下单、撤单，结果经 callback 回调。
 *
 * 内部持有 market/trader sender，recv 处理 PUB_MKT/ORD_STS 并序列化至 callback。
 * 供 Python 绑定或非 C++ 宿主调用。
 */
#ifndef __PLOUTUS_PRICER_CALLBACK_PRICER_T__
#define __PLOUTUS_PRICER_CALLBACK_PRICER_T__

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
        /* C 回调式 Pricer：place_order / subscribe 转发 Ts/Ss，回报经 callback_ 输出。 */
        class callback_pricer_t : public i::receptor_i, public std::enable_shared_from_this<callback_pricer_t>
        {
            public:
                callback_pricer_t(std::shared_ptr<ploutus::i::sender_i> market, std::shared_ptr<ploutus::i::sender_i> trader, void (*callback)(uint32_t, const char*, size_t));
                ~callback_pricer_t(void);
                callback_pricer_t(const callback_pricer_t&) = delete;
                callback_pricer_t& operator = (const callback_pricer_t&) = delete;

                void kill();
                void place_order(
                    const std::string& contract,
                    double price,
                    int64_t volume,
                    place_order_t_direction_t direction,
                    place_order_t_time_condition_t time_condition, 
                    place_order_t_operation_type_t type =  place_order_t::NORMAL, 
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

                void unsubscribe();
                void subscribe(const std::string& contract, int data_type);
                void query_order(const std::string& query_str, const int kind);
                void cancel_order(uint64_t local_id, const std::string& exchange_id = "");
                void money_transfer(const std::string& currency_kind, const std::string& account, const double amount, const bool is_trans_in);

            private:
                void (*callback_)(uint32_t, const char*, size_t);
                virtual void recv(const protobuf::msg_t& msg) override final;

            private:
                std::shared_timed_mutex mutex_;
                std::weak_ptr<ploutus::i::sender_i> market_;
                std::shared_ptr<ploutus::i::sender_i> trader_;
        };
    }
}
#endif
