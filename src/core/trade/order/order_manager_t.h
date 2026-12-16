/*
 * 2026 Hvate
 * All rights reserved.
 *
 * order_manager_t.h — Ts 侧的订单生命周期表：在管订单、反手拆单、发送结果未知的请求、终态回报对不上的待核对订单。
 * 只管状态和状态转移规则，不发单、不落账、不记流水、不报告警，这些由 trade_server_t 按这里的结果去做。
 * 只在 Ts 工作线程上用，不加锁。累计成交量、保证金等以账本（order_ledger_t）为准，这里不重复记。
 */
#ifndef __PLOUTUS_OMS_ORDER_MANAGER_T__
#define __PLOUTUS_OMS_ORDER_MANAGER_T__

#include "split_order_t.h"

#include "protobuf/order_t.pb.h"
#include "ploutus/interface/receptor_i.h"

#include <map>
#include <chrono>
#include <memory>
#include <string>
#include <vector>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace ploutus
{
    namespace trade
    {
        using ploutus::protobuf::cancel_order_t;
        using ploutus::protobuf::order_result_t;

        class order_manager_t final
        {
            public:
                /* 发送结果未知的请求：柜台 send 抛了异常，不知道柜台收没收到 */
                enum class pending_request_t { place, cancel };

                /* 一笔在管订单（发往柜台的单，含拆单子单和重启接管的旧单）在 Ts 侧的状态 */
                struct order_state_t
                {
                    std::shared_ptr<i::receptor_i> receptor;        // 交给柜台的回报接收方；柜台实现可只留弱引用，由这里持有
                    std::weak_ptr<i::receptor_i> owner;             // 下单策略
                    std::optional<cancel_order_t> deferred_cancel;  // 柜台还没给撤单所需编号时挂起的撤单
                    uint64_t parent_id = 0;                         // 拆单子单的父单号；0 表示不是子单
                    bool ready_to_cancel = false;                   // 柜台已给撤单所需编号
                    bool cancel_in_flight = false;                  // 撤单已发出、还没有结果
                    std::string broker_session;                     // 下单会话；回报带的会话须与它一致
                    bool journal_bound = false;                     // 已在流水中记下 Td 单号
                    bool journal_session_bound = false;             // 已在流水中记下下单会话
                };

                /* 终态回报对不上账本、被拒收的订单 */
                struct suspect_order_t
                {
                    std::chrono::steady_clock::time_point since;    // 第一次被拒收的时间
                    unsigned attempts = 0;                          // 已轮询次数
                    order_result_t last_report;                     // 最近一条被拒收的终态回报
                };

                /* 撤单前按订单状态的处理 */
                enum class cancel_step_t
                {
                    skip,       // 撤单在途，不重复发
                    deferred,   // 柜台还没给撤单所需编号：已挂起，等能撤的回报到了再发
                    send,       // 现在发
                };

                // —— 在管订单 ——

                /* 登记一笔订单（同号覆盖），返回表里状态的引用；表是 std::map，增删别的订单不会让它失效 */
                order_state_t& add(uint64_t ts_id, order_state_t state);

                order_state_t* find(const uint64_t ts_id)
                {
                    const auto order = orders_.find(ts_id);
                    return order == orders_.end() ? nullptr : &order->second;
                }

                bool contains(const uint64_t ts_id) const { return orders_.find(ts_id) != orders_.end(); }
                std::size_t size() const { return orders_.size(); }

                /* 所有在管订单的单号（升序）；要边遍历边发撤单时先取一份，发单路径可能改表 */
                std::vector<uint64_t> ids() const;

                /* 撤单前看订单状态：撤单在途的跳过；还不能撤的把 cancel 挂起；否则返回 send，由调用方发 */
                static cancel_step_t prepare_cancel(order_state_t& order, const cancel_order_t& cancel);

                // —— 回报（账本已接受之后） ——

                /* 清掉有了结果的未知请求：下单请求见到任何回报即有结果；撤单请求要见到结单或拒撤 */
                void settle_request(const uint64_t ts_id, const order_result_t& result)
                {
                    if (!pending_.empty()) settle_pending(ts_id, result);
                }

                /*
                 * 订单结束：离开订单表和待核对表，返回它的父单号（不是拆单子单时为 0）。之前取到的状态引用随之失效。
                 * 只在真正结单时调用：重复的旧回报、撤单拒绝通知也能通过账本校验，但说明不了订单的去向。
                 */
                uint64_t complete(uint64_t ts_id);

                /* 未结束订单的回报：记下能否撤单，拒撤清掉撤单在途；能撤且有挂起的撤单时取出返回，调用方随即发出 */
                static std::optional<cancel_order_t> on_live_report(order_state_t& order, bool cancel_ready, order_result_t::status_t status);

                // —— 结果未知的请求、待核对的订单（Ts 每 3 秒轮询一笔） ——

                /* 柜台 send 抛异常：记为结果未知（同号覆盖） */
                void mark_pending(const uint64_t ts_id, const pending_request_t request) { pending_[ts_id] = request; }
                const std::map<uint64_t, pending_request_t>& pending_requests() const { return pending_; }

                /* 重新登录后在管订单逐笔查一遍：skip(ts_id) 为真的跳过，已在表里的不覆盖；返回新加入的笔数 */
                template <typename Skip>
                std::size_t queue_live_orders(Skip skip)
                {
                    std::size_t queued = 0;
                    for (const auto& entry : orders_)
                    {
                        if (!skip(entry.first) && pending_.emplace(entry.first, pending_request_t::place).second) ++queued;
                    }
                    return queued;
                }

                /* 终态回报被账本拒收：记为待核对，已在表里的只换最近一条回报；新加入时返回 true */
                bool mark_suspect(uint64_t ts_id, const order_result_t& report, std::chrono::steady_clock::time_point now);

                suspect_order_t* find_suspect(const uint64_t ts_id)
                {
                    const auto suspect = suspects_.find(ts_id);
                    return suspect == suspects_.end() ? nullptr : &suspect->second;
                }

                const suspect_order_t* find_suspect(const uint64_t ts_id) const
                {
                    const auto suspect = suspects_.find(ts_id);
                    return suspect == suspects_.end() ? nullptr : &suspect->second;
                }

                const std::map<uint64_t, suspect_order_t>& suspect_orders() const { return suspects_; }

                /* 有结果未知的请求或待核对的订单 */
                bool needs_reconciliation() const { return !pending_.empty() || !suspects_.empty(); }

                /* 下一笔要查的单号：两张表合起来按 Ts 单号轮转，到头后从最小的重来；都空时返回空 */
                std::optional<uint64_t> next_to_reconcile();

                // —— 反手拆单 ——

                /* 登记父单（按 split.parent_id()）；子单在 add 时带上 parent_id */
                void add_split(split_order_t split);

                split_order_t* find_split(const uint64_t parent_id)
                {
                    const auto split = splits_.find(parent_id);
                    return split == splits_.end() ? nullptr : &split->second;
                }

                void remove_split(const uint64_t parent_id) { splits_.erase(parent_id); }

            private:
                void settle_pending(uint64_t ts_id, const order_result_t& result);
                /* pending_ 和 suspects_ 里大于 last（inclusive 时不小于）的最小单号 */
                std::optional<uint64_t> first_after(uint64_t last, bool inclusive) const;

                // 有序表：撤全部挂单、轮询核对都按 Ts 单号的顺序走；在管订单通常几十笔，std::map 的查找够快、节点地址稳定
                std::map<uint64_t, order_state_t> orders_;
                std::map<uint64_t, split_order_t> splits_;              // 父单号 → 拆单
                std::map<uint64_t, pending_request_t> pending_;         // 发送结果未知、等查单核对的请求
                std::map<uint64_t, suspect_order_t> suspects_;          // 终态回报被拒收、待核对的订单
                uint64_t last_reconciled_id_ = 0;                       // 上一笔查过的单号（轮询游标）
        };
    } // namespace trade
} // namespace ploutus

#endif
