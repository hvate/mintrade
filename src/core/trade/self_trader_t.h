/*
 * 2026 Hvate
 * All rights reserved.
 *
 * self_trader_t — 本模块核心类型声明。
 */
#ifndef __PLOUTUS_OMS_SELF_TRADER_T__
#define __PLOUTUS_OMS_SELF_TRADER_T__

#include "order_router_t.h"
#include "protobuf/order_t.pb.h"
#include "ploutus/interface/sender_i.h"
#include "ploutus/interface/receptor_i.h"
#include "types/market_data_t.h"

#include <map>
#include <mutex>
#include <atomic>
#include <memory>
#include <vector>
#include <string>
#include <cstdint>

namespace ploutus
{
    namespace trade
    {
        class self_trader_t : public i::sender_i, public i::receptor_i, public std::enable_shared_from_this<self_trader_t>
        {
            public:
                explicit self_trader_t(std::shared_ptr<i::sender_i> ts);
                static std::shared_ptr<self_trader_t> new_self_trader(const std::string& contract, std::shared_ptr<i::sender_i> ts, std::shared_ptr<i::sender_i> ss);

                ~self_trader_t();
                self_trader_t(const self_trader_t&) = delete;
                self_trader_t& operator = (const self_trader_t&) = delete;

                virtual void recv(const protobuf::msg_t& msg) override final;
                virtual void send(protobuf::msg_t& msg, std::shared_ptr<i::receptor_i> receptor) final;

            private:
                struct record_t
                {
                    protobuf::place_order_t order;   // 原始下单请求
                    protobuf::order_result_t result; // 自撮合合并后的回报状态
                };

                typedef uint64_t lid_t;
                typedef uint64_t rid_t;
                typedef uint64_t nano_t;

            private:
                void self_trade();
                void place_orders_before(uint64_t time);
                void handle_new(const protobuf::order_result_t& result);
                void relay_result(const protobuf::order_result_t& result);
                void find_buy_sell_lids(std::vector<uint64_t>& buy_lids, std::vector<uint64_t>& sell_lids);
                void sort_buy_sell_lids(std::vector<uint64_t>& buy_lids, std::vector<uint64_t>& sell_lids);
                void add_record(uint64_t lid, const protobuf::place_order_t& place_order, const protobuf::order_result_t& order_result);

                /**
                 * @param buy_lids from low to high
                 * @param sell_lids from high to low
                */
                void force_done_no_lock(record_t& record);
                void place_order_no_lock(record_t& record);
                void cancel_local_no_lock(lid_t lid, std::shared_ptr<i::receptor_i> receptor);
                void reject_cancel_no_lock(lid_t lid, std::shared_ptr<i::receptor_i> receptor);

                void accept_result_no_lock(record_t& record);
                void report_result_no_lock(record_t& record);
                void bind_ts_id_no_lock(lid_t lid, lid_t ts_id);
                void trade_no_lock(record_t& record, int64_t volume, double price);
                void update_result_no_lock(record_t& record, int64_t volume, double price);
                void match_trade(std::vector<uint64_t>& buy_lids, std::vector<uint64_t>& sell_lids);

            private:
                uint64_t lid_{};                             // 当前处理上下文 local_id
                std::mutex mutex_;
                std::atomic<uint64_t> id_{0};                // 自分配 local_id 递增计数
                std::map<lid_t, rid_t> lid2rid_;             // local_id → Ts strategy local_id
                std::map<rid_t, lid_t> rid2lid_;             // Ts strategy local_id → self local_id
                std::map<lid_t, lid_t> lid2tsid_;            // self local_id → Ts strategy local_id
                std::map<lid_t, lid_t> tsid2lid_;            // Ts strategy local_id → self local_id
                std::vector<lid_t> waiting_lids_;            // 待自撮合的 local_id 队列（按时间序）
                std::shared_ptr<i::sender_i> ts_;            // 外层 trade_server；自成交后 relay ORD_STS
                types::market_data_t* market_data_;         // ACK_MKT 绑定；match_trade 定价
                std::map<lid_t, record_t> lid2record_;       // local_id → 委托记录
                std::shared_ptr<order_router_t> router_;     // 登记 local_id → 本实例 receptor
                std::vector<lid_t> pending_forward_lids_;    // 已转发 Ts、待 NEW 绑定 ts id
        };
    }
}

#endif
