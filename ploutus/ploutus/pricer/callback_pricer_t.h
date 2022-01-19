/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Zyan Wu
 */
#ifndef __PLOUTUS_PRICER_CALLBACK_PRICER_T__
#define __PLOUTUS_PRICER_CALLBACK_PRICER_T__

#include "../protobuf/msg_t.h"
#include "../i/sender_i.h"
#include "../i/receptor_i.h"
#include "protobuf/order_t.pb.h"

#include <atomic>
#include <string>
#include <mutex>
#include <shared_mutex>

namespace ploutus
{
    namespace pricer
    {
        class callback_pricer_t:
            public i::receptor_i,
            public std::enable_shared_from_this<callback_pricer_t>
        {
        public:
            callback_pricer_t(
                std::shared_ptr<ploutus::i::sender_i> market,
                std::shared_ptr<ploutus::i::sender_i> trader,
                void (*callback)(uint32_t, const char *, size_t));
            ~callback_pricer_t(void);
            callback_pricer_t(const callback_pricer_t &) = delete;
            callback_pricer_t & operator = (const callback_pricer_t &) = delete;
            void kill();
            void place_order(
                const std::string & contract,
                double price,
                int64_t volume,
                ploutus::protobuf::place_order_t_direction_t direction,
                ploutus::protobuf::place_order_t_time_condition_t time_condition,
                ploutus::protobuf::place_order_t_operation_type_t type=ploutus::protobuf::place_order_t::NORMAL, 
                int logical_id = -1);
            void batch_place_order(
                int n,
                const char* contract_list[],
                double* price_list,
                int64_t* volume_list,
                ploutus::protobuf::place_order_t_direction_t* direction_list,
                ploutus::protobuf::place_order_t_time_condition_t* time_condition_list,
                ploutus::protobuf::place_order_t_operation_type_t* type_list,
                int32_t* logical_id_list);
            void cancel_order(
                uint64_t local_id,
                const std::string & exchange_id = "");
            void subscribe(const std::string & contract, int data_type);
            void unsubscribe();
            void money_transfer(
               const std::string & currency_kind,
               const std::string & account,
               const double amount,
               const bool is_trans_in);
            void query_order(
               const std::string & queryStr,
               const int kind);
        private:
            virtual void recv(const protobuf::msg_t & msg) override final;
        private:
            std::weak_ptr<ploutus::i::sender_i> market_;
            std::shared_ptr<ploutus::i::sender_i> trader_;
            void (*callback_)(uint32_t, const char*, size_t);
            std::shared_timed_mutex mutex_;
        };
    }
}
#endif
