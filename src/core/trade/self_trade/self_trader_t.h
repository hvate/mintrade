/*
 * 2026 Hvate
 * All rights reserved.
 *
 * self_trader_t — 同一合约内的本地撮合层。
 *
 * 策略下单先留在本地（unsent_ids_），每个行情 tick 先把价格交叉的买卖单按中间价
 * 内部成交，剩余未成交且早于本 tick 的订单再转发给 Ts；Ts 回报映射回本地 id 后
 * 通过 router_ 回给原策略。
 */
#ifndef __PLOUTUS_OMS_SELF_TRADER_T__
#define __PLOUTUS_OMS_SELF_TRADER_T__

#include "ploutus/trade/order/order_router_t.h"
#include "types/market_data_t.h"
#include "ploutus/protobuf/order_result_ops.h"
#include "ploutus/interface/sender_i.h"
#include "ploutus/interface/receptor_i.h"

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
                /* 按 (Ts 实例, 合约) 复用本地撮合器，并代其向 ss 订阅行情；只存 weak_ptr。 */
                static std::shared_ptr<self_trader_t> new_self_trader(const std::string& contract, std::shared_ptr<i::sender_i> ts, std::shared_ptr<i::sender_i> ss);

                ~self_trader_t();
                self_trader_t(const self_trader_t&) = delete;
                self_trader_t& operator = (const self_trader_t&) = delete;

                virtual void recv(const protobuf::msg_t& msg) override final;
                virtual void send(protobuf::msg_t& msg, std::shared_ptr<i::receptor_i> receptor) final;

            private:
                class forwarded_order_receptor_t;

                struct record_t
                {
                    protobuf::place_order_t order;                // 下单请求；volume 随内部成交递减
                    protobuf::order_result_t result;              // 合并内部成交与 Ts 回报后的累计状态
                    std::shared_ptr<i::receptor_i> ts_receptor;   // 已转发 Ts 时接收 Ts 回报；为空表示仍在本地
                    bool cancel_requested = false;                // 转发后、Ts id 绑定前收到的撤单，绑定后补发
                };

                using self_id_t = uint64_t;   // 本实例分配的订单 id（策略看到的 local_id）

                /*
                 * 待投递的回报。持锁时只往 outbox_ 里放，解锁后再调用策略：
                 * 策略在回调里会再下单/撤单（重入本类），也可能持有自己的策略锁，
                 * 持锁回调会自锁或与策略锁反向加锁而死锁。
                 */
                struct outgoing_t
                {
                    protobuf::order_result_t result;
                    std::shared_ptr<i::receptor_i> receptor;   // 为空时经 router_ 按 local_id 投递
                };

            private:
                void cancel_order(const protobuf::cancel_order_t& cancel, const std::shared_ptr<i::receptor_i>& receptor);
                void place_order(const protobuf::place_order_t& order, const std::shared_ptr<i::receptor_i>& receptor);
                void match_unsent_orders();
                void send_unsent_orders_before(uint64_t time);
                void on_forwarded_report(self_id_t self_id, const protobuf::order_result_t& result);
                void relay_result(const protobuf::order_result_t& result);
                /* 内部撮合：收集本地买卖单 → 按价格排序 → 从最优价开始成交 */
                void collect_unsent_buys_sells(std::vector<self_id_t>& buy_ids, std::vector<self_id_t>& sell_ids);
                void sort_by_match_priority(std::vector<self_id_t>& buy_ids, std::vector<self_id_t>& sell_ids);
                void add_record(self_id_t self_id, const protobuf::place_order_t& place_order, const protobuf::order_result_t& order_result);

                void force_done_no_lock(record_t& record);
                void cancel_local_no_lock(self_id_t self_id, std::shared_ptr<i::receptor_i> receptor);
                static protobuf::order_result_t make_cancel_reject(self_id_t self_id);
                void reject_cancel_no_lock(self_id_t self_id, std::shared_ptr<i::receptor_i> receptor);
                /* 持锁调用：取走 outbox_ 中积累的回报。 */
                std::vector<outgoing_t> take_outbox_no_lock();
                /* 不持锁调用：按顺序投递回报。 */
                void deliver(std::vector<outgoing_t>& outgoing);

                void accept_result_no_lock(record_t& record);
                void report_result_no_lock(record_t& record);
                void trade_no_lock(record_t& record, int64_t volume, double price);
                void update_result_no_lock(record_t& record, int64_t volume, double price);
                /*
                 * @param buy_ids 买价从低到高，从尾部（最高买价）开始撮合
                 * @param sell_ids 卖价从高到低，从尾部（最低卖价）开始撮合
                 */
                void match_crossing_orders(std::vector<self_id_t>& buy_ids, std::vector<self_id_t>& sell_ids);

            private:
                std::mutex mutex_;
                std::atomic<uint64_t> next_self_id_{0};                    // 下一个本地订单 id
                std::map<self_id_t, self_id_t> lid2tsid_;         // 本地 id → Ts id（已转发且 Ts 已接单）
                std::map<self_id_t, self_id_t> tsid2lid_;         // Ts id → 本地 id
                std::vector<self_id_t> unsent_ids_;                        // 尚未转发 Ts、可参与内部撮合的订单（按下单顺序）
                std::shared_ptr<i::sender_i> ts_;                          // 下游 trade_server
                types::market_data_t* market_data_;                        // ACK_MKT 绑定的行情，取 tick 时间
                std::map<self_id_t, record_t> lid2record_;              // 本地 id → 订单记录（终态后删除）
                std::shared_ptr<order_router_t> router_;                   // 本地 id → 下单策略的 receptor
                std::vector<outgoing_t> outbox_;                           // 持锁期间产生、待解锁后投递的回报
        };
    }
}

#endif
