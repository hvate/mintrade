/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 * @author Zyan Wu
 */

#ifndef __PLOUTUS_OMS_SELF_TRADER_T__
#define __PLOUTUS_OMS_SELF_TRADER_T__

#include "../i/sender_i.h"
#include "../i/receptor_i.h"
#include "../signal/market_data_t.h"
#include "protobuf/order_t.pb.h"

#include "strategy_manager_t.h"

#include <string>
#include <mutex>
#include <atomic>
#include <vector>

namespace ploutus
{
    namespace trade
    {
        class self_trader_t :
            public i::sender_i,
            public i::receptor_i,
            public std::enable_shared_from_this<self_trader_t>
        {
            private:
                struct record_t
                {
                    protobuf::place_order_t order;
                    protobuf::order_result_t result;
                };
                typedef uint64_t lid_t;
                typedef uint64_t rid_t;
                typedef uint64_t nano_t;
            public:
                self_trader_t(std::shared_ptr<i::sender_i> ts);
                static std::shared_ptr<self_trader_t> new_self_trader(
                        const std::string & contract,
                        std::shared_ptr<i::sender_i> ts,
                        std::shared_ptr<i::sender_i> ss);
                ~self_trader_t();
                self_trader_t(const self_trader_t &) = delete;
                self_trader_t & operator = (const self_trader_t &) = delete;

                virtual void send(
                        protobuf::msg_t & msg,
                        std::shared_ptr<i::receptor_i> receptor) final;
                virtual void recv(const protobuf::msg_t & msg) override final;
            private:
                void add_record(
                        uint64_t lid,
                        const protobuf::place_order_t & place_order,
                        const protobuf::order_result_t & order_result);
                void place_orders_before(uint64_t time);
                void handle_new(const protobuf::order_result_t & result);
                void relay_result(const protobuf::order_result_t & result);
                void self_trade();
                void find_bud_sell_lids(std::vector<uint64_t> & buy_lids, std::vector<uint64_t> & sell_lids);
                void sort_buy_sell_lids(std::vector<uint64_t> & buy_lids, std::vector<uint64_t> & sell_lids);
                /**
                 * @param buy_lids from low to high
                 * @param sell_lids from high to low
                 */
                void match_trade(std::vector<uint64_t> & buy_lids, std::vector<uint64_t> & sell_lids);
                void place_order_no_lock(record_t & record);
                void trade_no_lock(record_t & record, int64_t volume, double price);
                void accept_result_no_lock(record_t & record);
                void update_result_no_lock(record_t & record, int64_t volume, double price);
                void force_done_no_lock(record_t & record);
                void report_result_no_lock(record_t & record);
            private:
                std::shared_ptr<i::sender_i> ts_;
                std::shared_ptr<strategy_manager_t> sm_;

                signal::market_data_t * market_data_;
                std::vector<lid_t> waiting_lids_;
                std::map<lid_t, record_t> lid2record_;
                std::map<lid_t, rid_t> lid2rid_;
                std::map<rid_t, lid_t> rid2lid_;
                std::atomic<uint64_t> id_{0};
                uint64_t lid_{};
                std::mutex mutex_;
        };
    }
}

#endif

