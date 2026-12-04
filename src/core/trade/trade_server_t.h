/*
 * 2026 Hvate
 * All rights reserved.
 *
 * trade_server_t.h — Ts 编排层：规则链、唯一账本与回报路由。
 * 公开接口保持稳定（Python mkt.cpp 依赖 init_query / reload_config /
 * reload_position / print_positions / reset_margin，签名不得改）。
 */
#ifndef __PLOUTUS_OMS_TRADE_SERVER_T__
#define __PLOUTUS_OMS_TRADE_SERVER_T__


#include "protobuf/msg_t.h"
#include "order_types_t.h"
#include "order_rules_t.h"
#include "order_ledger_t.h"
#include "order_router_t.h"
#include "protobuf/order_t.pb.h"
#include "protobuf/query_t.pb.h"
#include "ploutus/interface/sender_i.h"
#include "ploutus/interface/receptor_i.h"

#include <deque>
#include <atomic>
#include <memory>
#include <mutex>
#include <string>

namespace ploutus
{
    namespace trade
    {
        class trade_server_t : public i::sender_i, public i::receptor_i, public std::enable_shared_from_this<trade_server_t>
        {
            public:
                static std::shared_ptr<trade_server_t> new_trade_server(std::shared_ptr<i::sender_i> td, bool allow_close_today = true);
                ~trade_server_t();

                trade_server_t(const trade_server_t&) = delete;
                trade_server_t& operator = (const trade_server_t&) = delete;

                void init_query();
                void send_init_customer_capital_query();
                void reload_config();
                void reload_position();
                // 调整本系统允许使用的总保证金预算，正数增加、负数减少。
                void reset_margin(long diff);
                void update_price_limits(const std::string& contract, double max_price, double min_price);
                void print_positions(const std::string& contract);
                strategy_position_state_t strategy_position(const std::string& contract,
                    std::shared_ptr<receptor_i> receptor);
                int64_t strategy_inflight_volume(const std::string& contract,
                    std::shared_ptr<receptor_i> receptor);

                bool has_receptor_for_test(const uint64_t id);

                virtual void recv(const protobuf::msg_t& msg) override final;
                virtual void send(protobuf::msg_t& msg, std::shared_ptr<receptor_i> receptor) final;

            private:
                trade_server_t(std::shared_ptr<i::sender_i> td, bool allow_close_today);

                void pop_pending();
                void push_pending_single(uint64_t id);
                bool consume_pending_new_id(uint64_t& to_id);
                void push_pending_batch(std::deque<uint64_t> ids);
                bool prepare_order(place_order_t& order, uint64_t id, uint64_t now, std::shared_ptr<receptor_i> receptor);

            private:
                struct pending_map_ctx_t
                {
                    enum kind_t { SINGLE, BATCH } kind;
                    uint64_t single_id = 0;
                    std::deque<uint64_t> batch_ids;
                };

            private:
                std::recursive_mutex mutex_;
                std::shared_ptr<i::sender_i> td_;

                std::atomic<bool> query_pos_{false};
                std::atomic<bool> query_cap_{false};
                std::atomic<bool> init_query_awaiting_capital_{false};

                rule_chain_t rules_;
                bool allow_close_today_ = true;
                std::shared_ptr<order_ledger_t> ledger_;
                std::shared_ptr<order_router_t> router_;

                std::deque<pending_map_ctx_t> pending_stack_;
        };

    } // namespace trade
} // namespace ploutus

#endif
