/*
 * 2026 Hvate
 * All rights reserved.
 *
 * trade_server_t.h — Ts 编排层：规则链、唯一账本与回报路由（Actor / 单写者）。
 * 公开接口保持稳定（Python mkt.cpp 依赖 init_query / reload_config /
 * reload_position / print_positions / reset_margin，签名不得改）。
 *
 * 并发模型（路线 A）：
 *   - 所有 public 入口只把「命令」投递到 mailbox，立即返回；
 *   - 唯一工作线程 run() 串行执行命令：改状态 + 调 td_adapter_->send / receptor->recv；
 *   - 无业务锁、无锁内回调、无跨线程状态竞争；策略在回调里再 send 只是再投一条命令。
 */
#ifndef __PLOUTUS_OMS_TRADE_SERVER_T__
#define __PLOUTUS_OMS_TRADE_SERVER_T__


#include "order_types_t.h"
#include "order_rules_t.h"
#include "order_ledger_t.h"
#include "order_router_t.h"
#include "protobuf/msg_t.h"
#include "protobuf/order_t.pb.h"
#include "protobuf/query_t.pb.h"
#include "ploutus/interface/sender_i.h"
#include "ploutus/interface/receptor_i.h"

#include <deque>
#include <map>
#include <mutex>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <cstdint>
#include <functional>
#include <condition_variable>
#include <chrono>

namespace ploutus
{
    namespace trade
    {
        using ploutus::protobuf::place_order_t;
        using ploutus::protobuf::query_order_t;
        using ploutus::protobuf::cancel_order_t;
        using ploutus::protobuf::order_result_t;
        using ploutus::protobuf::query_position_t;
        using ploutus::protobuf::batch_place_order_t;
        using ploutus::protobuf::query_customercapital_t;

        class trade_server_t : public i::sender_i, public i::receptor_i
        {
            public:
                static std::shared_ptr<trade_server_t> new_trade_server(std::shared_ptr<i::sender_i> td, bool allow_close_today = true);
                ~trade_server_t();

                trade_server_t(const trade_server_t&) = delete;
                trade_server_t& operator = (const trade_server_t&) = delete;

                void init_query();
                void reload_config();
                void reload_position();
                void reset_margin(long diff);
                void send_init_customer_capital_query();
                void print_positions(const std::string& contract);
                void update_price_limits(const std::string& contract, double max_price, double min_price);
                int64_t strategy_inflight_volume(const std::string& contract, std::shared_ptr<receptor_i> receptor);
                strategy_position_state_t strategy_position(const std::string& contract, std::shared_ptr<receptor_i> receptor);

                bool has_receptor_for_test(const uint64_t id);

                // 返回入队的系统订单号，策略仍通过 ORD_STS 获知风控和柜台结果。
                uint64_t submit_order(const place_order_t& order, std::shared_ptr<receptor_i> receptor);
                enum class pending_request_t { place, cancel };
                std::map<uint64_t, pending_request_t> pending_requests();

                virtual void recv(const protobuf::msg_t& msg) override final;
                virtual void send(protobuf::msg_t& msg, std::shared_ptr<receptor_i> receptor) final;

                // 阻塞至 mailbox 清空（单测 / 关停前对齐用；不得在工作线程调用）。
                void wait_idle();

            private:
                class td_order_receptor_t;

                struct td_order_context_t
                {
                    std::shared_ptr<receptor_i> receptor; // 柜台实现可只保留接收者的弱引用。
                    std::weak_ptr<receptor_i> owner;
                    std::optional<cancel_order_t> deferred_cancel;
                    bool ready_to_cancel = false;
                    bool cancel_in_flight = false;
                    std::string broker_session;
                };

                trade_server_t(std::shared_ptr<i::sender_i> td, bool allow_close_today);

                void stop();
                void run();
                bool post(std::function<void()> job);
                void post_td_order_report(uint64_t order_id, const order_result_t& report);
                void reconcile_next_order();

                // —— 以下只在工作线程执行（无锁）——
                void request_initial_position_snapshot();
                void request_capital_snapshot();
                void handle_td_order_report(uint64_t order_id, const order_result_t& result);
                void on_position_report(const query_position_t& position);
                void on_capital_report(const query_customercapital_t& capital);
                void forward_query(query_order_t& query, std::shared_ptr<receptor_i> receptor);
                void handle_cancel_request(cancel_order_t& cancel, std::shared_ptr<receptor_i> receptor, bool external);
                void send_td_order_request(uint64_t order_id, protobuf::msg_t& request, const td_order_context_t& context);
                void forward_td_cancel(uint64_t order_id, const cancel_order_t& cancel, td_order_context_t& context);
                void submit_order_to_td(uint64_t order_id, place_order_t& order, const std::shared_ptr<receptor_i>& receptor);

                bool admit_order(place_order_t& order, uint64_t id, uint64_t now,
                    const std::shared_ptr<receptor_i>& receptor, const std::shared_ptr<receptor_i>& owner);

            private:
                std::shared_ptr<i::sender_i> td_adapter_;

                rule_chain_t rules_;
                bool allow_close_today_ = true;
                std::shared_ptr<order_ledger_t> ledger_;
                std::shared_ptr<order_router_t> router_;

                std::map<uint64_t, td_order_context_t> td_orders_;
                std::map<uint64_t, pending_request_t> pending_requests_;
                uint64_t last_reconciled_id_ = 0;
                std::chrono::steady_clock::time_point next_reconciliation_{};

                // 只在工作线程触碰
                bool position_snapshot_applied_ = false;
                bool capital_snapshot_applied_ = false;
                bool query_capital_after_position_ = false;
                bool awaiting_position_snapshot_ = false;

                // Actor 运行时
                std::weak_ptr<trade_server_t> self_weak_;
                std::shared_ptr<receptor_i> snapshot_receptor_;
                std::deque<std::function<void()>> mailbox_;
                mutable std::mutex mailbox_mutex_;
                std::condition_variable mailbox_cv_;
                bool stopping_ = false;
                std::thread worker_;
                std::size_t active_jobs_ = 0;   // 已取件但尚未执行完的命令数（含嵌套投递）

        };

    } // namespace trade
} // namespace ploutus

#endif
