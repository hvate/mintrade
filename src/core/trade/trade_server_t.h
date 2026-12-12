/*
 * 2026 Hvate
 * All rights reserved.
 *
 * trade_server_t.h — Ts 编排层：规则链、唯一账本与回报路由（Actor / 单写者）。
 * 公开接口保持稳定（Python mkt.cpp 依赖 init_query / reload_config /
 * reload_position / log_position / reset_margin，签名不得改）。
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
#include "order_journal_t.h"
#include "protobuf/msg_t.h"
#include "protobuf/order_t.pb.h"
#include "protobuf/query_t.pb.h"
#include "ploutus/interface/sender_i.h"
#include "ploutus/interface/receptor_i.h"

#include <map>
#include <cmath>
#include <deque>
#include <mutex>
#include <vector>
#include <chrono>
#include <future>
#include <memory>
#include <string>
#include <thread>
#include <cstdint>
#include <optional>
#include <functional>
#include <condition_variable>

namespace ploutus
{
    namespace trade
    {
        using ploutus::protobuf::place_order_t;
        using ploutus::protobuf::query_order_t;
        using ploutus::protobuf::cancel_order_t;
        using ploutus::protobuf::order_result_t;
        using ploutus::protobuf::query_position_t;
        using ploutus::protobuf::query_placeorder_t;
        using ploutus::protobuf::batch_place_order_t;
        using ploutus::protobuf::query_customercapital_t;

        /**
         * 策略重启后认领到的状态（订单流水 + 柜台查询）：
         * volume / avg_filled_price 为该策略在该合约上当日已成交的净手数和均价；
         * live_orders 为接管过来、仍在柜台挂着的订单（ts_id 即之前的 Ts 单号）。
         */
        struct recovered_owner_state_t
        {
            struct live_order_t
            {
                uint64_t ts_id  = 0;
                int64_t  remain = 0;     // 带符号剩余手数
                double   price  = 0.0;
            };

            int64_t volume = 0;
            double  avg_filled_price = NAN;
            std::vector<live_order_t> live_orders;
        };

        class trade_server_t : public i::sender_i, public i::receptor_i
        {
            public:
                using claim_callback_t = std::function<void(const recovered_owner_state_t&)>;

                static std::shared_ptr<trade_server_t> new_trade_server(std::shared_ptr<i::sender_i> td, bool allow_close_today = true);
                ~trade_server_t();

                trade_server_t(const trade_server_t&) = delete;
                trade_server_t& operator = (const trade_server_t&) = delete;

                void init_query();
                void reload_config();
                void reload_position();
                void reset_margin(long diff);
                // 在 Ts 工作线程把该合约的账本持仓、在途与保证金打到日志（运维排查用）
                void log_position(const std::string& contract);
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

                /**
                 * 打开订单流水文件（每个账户每个交易日一个），须在 init_query 和第一笔下单之前调用。
                 * 读回上次运行的记录：Ts 单号从其中最大值之后继续编号；
                 * 仍未完结的订单在挂单快照到达后与柜台核对，仍在挂的接管过来等策略认领。
                 * 阻塞到读回完成；不得在工作线程调用。
                 */
                bool open_journal(const std::string& path);

                /**
                 * 策略按名字认领上次运行留下的订单和当日持仓。
                 * 挂单核对完成后在 Ts 工作线程回调 on_claimed，随后向 receptor 逐笔推送接管订单的 ACCEPT。
                 * 未打开流水时立即回调空状态。
                 */
                void claim_orders(const std::string& owner, const std::string& contract,
                    std::shared_ptr<receptor_i> receptor, claim_callback_t on_claimed);

                /**
                 * 待核对订单：柜台给了终态回报，但累计量和账本对不上（成交回退、超出委托量、剩余量不为 0 等），
                 * 回报被拒收。订单和它占的保证金都保留，策略也收不到终态，直到：
                 *   - 向柜台查询（Td 实现 order_recovery_i 时每 3 秒轮询）拿到能对上的回报；或
                 *   - 运维向柜台确认后调 force_complete_order 人工结单。
                 * 这期间每轮询 20 次（约 1 分钟）打一条 ERROR。
                 */
                struct unresolved_order_t
                {
                    uint64_t ts_id = 0;
                    std::string contract;
                    int64_t original = 0;           // 带符号委托量
                    int64_t known_filled = 0;       // 账本已确认的累计成交（带符号）
                    int64_t known_canceled = 0;     // 账本已确认的累计撤单（带符号）
                    order_result_t rejected_report; // 最近一条被拒收的终态回报
                    unsigned reconcile_attempts = 0;
                    double seconds_unresolved = 0.0;
                };
                std::vector<unresolved_order_t> unresolved_orders();

                /**
                 * 人工结单：向柜台确认订单已结束后，按柜台的累计成交把它结掉，账本释放在途占用，策略收到终态回报。
                 * filled_lots 为不带符号的累计成交手数，须在「账本已确认成交」到「委托量 − 已确认撤单」之间；
                 * 比账本已确认的多出成交时必须给 avg_filled_px（整单成交均价），否则沿用已知均价。
                 * 成交等于委托量时回 FILLED，否则回 CANCEL。订单不在挂、手数越界或缺均价时返回 false 并打 ERROR。
                 * 只用于确实已经结束的订单：结单后柜台若再来这张单的回报，会因找不到订单被丢弃。
                 */
                bool force_complete_order(uint64_t ts_id, int64_t filled_lots, double avg_filled_px = NAN);

            private:
                class td_receptor_t;

                struct order_state_t
                {
                    std::shared_ptr<receptor_i> receptor; // 柜台实现可只保留接收者的弱引用。
                    std::weak_ptr<receptor_i> owner;
                    std::optional<cancel_order_t> deferred_cancel;
                    bool ready_to_cancel = false;
                    bool cancel_in_flight = false;
                    std::string broker_session;
                    bool journal_bound = false;          // 已在流水中记下 Td 单号
                    bool journal_session_bound = false;  // 已在流水中记下下单会话
                };

                // 重启接管的旧单：Td 没有它的跟踪记录，回报走外部委托路径，撤单走 EXT_ABT
                struct adopted_order_t
                {
                    std::string owner;
                    std::string contract;
                    std::string exch_id;        // 柜台原样的交易所委托编号（撤单用）
                    uint64_t td_id = 0;
                    int64_t filled_counted = 0;  // 已计入恢复持仓的累计成交（认领前用）
                    bool claimed = false;
                };

                struct pending_claim_t
                {
                    std::string owner;
                    std::string contract;
                    std::shared_ptr<receptor_i> receptor;
                    claim_callback_t on_claimed;
                };

                /**
                 * 反手拆单：一个持仓桶平不完整笔时，规则链把策略的一笔下单拆成几段（先平后开）。
                 * 每段是一笔真实子单：自己的 Ts 单号、账本记录、订单流水和柜台委托。策略只看到父单号，
                 * 子单回报在 Ts 里合成父单回报（累计量相加，本次增量取子单的），子单全部结束时父单结束；
                 * 策略撤父单时撤掉所有还挂着的子单。
                 */
                struct split_leg_t
                {
                    uint64_t ts_id = 0;
                    place_order_t::direction_t direction = place_order_t::OPEN;
                    int64_t volume = 0;          // 带符号委托量
                    int64_t filled = 0;          // 累计成交（带符号）
                    int64_t canceled = 0;        // 累计撤单（带符号）
                    double  avg_filled_px = 0.0;
                    bool    done = false;
                    bool    rejected = false;    // 柜台拒单
                    order_result_t::reject_reason_t reason = order_result_t::NO_ERROR;
                };

                struct split_order_t
                {
                    place_order_t order;            // 策略的原始下单
                    std::weak_ptr<receptor_i> owner;
                    std::vector<split_leg_t> legs;
                    int64_t reported_filled = 0;    // 已报给策略的累计成交
                    int64_t reported_canceled = 0;  // 已报给策略的累计撤单
                    bool    reported = false;       // 已给策略发过回报
                };

                trade_server_t(std::shared_ptr<i::sender_i> td, bool allow_close_today);

                void stop();
                void run();
                bool post(std::function<void()> job);
                /**
                 * 在工作线程上执行 fn 并返回其结果：已在工作线程时直接执行，否则投递后阻塞等待。
                 * 关停后投递失败抛 std::runtime_error。
                 */
                template <typename F>
                auto call_on_worker(F fn) -> decltype(fn());
                void post_order_report(uint64_t ts_id, const order_result_t& report);
                void post_external_order_report(const order_result_t& report);
                void reconcile_next_order();
                void retry_snapshots();
                void arm_snapshot_retry(std::chrono::steady_clock::duration delay);

                // —— 以下只在工作线程执行（无锁）——
                void request_initial_position_snapshot();
                void request_capital_snapshot();
                /** 按 risk.conf capital_check_seconds 布置下一次盘中资金查询；为 0 或启动资金查询还没应答时不布置。 */
                void schedule_capital_check();
                void run_capital_check();
                void request_open_orders_snapshot();
                void on_open_orders_report(const query_placeorder_t& orders);
                void recover_from_snapshot(const query_placeorder_t* orders);
                void adopt_recovered_order(const journal_order_t& entry, const query_placeorder_t::info_t& row);
                void handle_adopted_report(uint64_t ts_id, order_result_t report);
                void cancel_adopted_order(uint64_t ts_id, order_state_t& context);
                void handle_adopted_cancel_rejected(const order_result_t& report);
                void complete_claim(pending_claim_t& claim);
                void journal_place(uint64_t id, const place_order_t& order, const std::shared_ptr<receptor_i>& owner);
                void handle_order_report(uint64_t ts_id, const order_result_t& result);
                // 账本校验并落账、记流水、转发策略；账本拒收时返回 false，不做其他处理
                bool apply_order_report(uint64_t ts_id, order_state_t& order, const order_result_t& td_report);
                void on_rejected_report(uint64_t ts_id, const order_result_t& td_report);
                bool force_complete_now(uint64_t ts_id, int64_t filled_lots, double avg_filled_px);
                unresolved_order_t describe_unresolved(uint64_t ts_id) const;
                void on_position_report(const query_position_t& position);
                void on_capital_report(const query_customercapital_t& capital);
                void forward_query(query_order_t& query, std::shared_ptr<receptor_i> receptor);
                void handle_cancel_request(cancel_order_t& cancel, std::shared_ptr<receptor_i> receptor, bool external);
                void send_to_td(uint64_t ts_id, protobuf::msg_t& request, const order_state_t& context);
                void send_cancel(uint64_t ts_id, const cancel_order_t& cancel, order_state_t& context);
                void place_order(uint64_t ts_id, place_order_t& order, const std::shared_ptr<receptor_i>& receptor);

                // 规则链准入；拒单时直接回 REJECT 给 receptor 并返回空
                std::optional<decision_t> admit_order(const place_order_t& order, uint64_t id, const std::shared_ptr<receptor_i>& receptor);
                // 登记一笔要发给柜台的订单：账本、流水、柜台回报接收方
                order_state_t& track_order(uint64_t id, const place_order_t& order, const decision_t& decision, uint64_t now,
                    const std::shared_ptr<receptor_i>& owner);
                void place_split_order(uint64_t parent_id, const place_order_t& order, const decision_t& decision, uint64_t now,
                    const std::shared_ptr<receptor_i>& receptor, const std::shared_ptr<receptor_i>& owner);
                // 账本已接受的回报交给策略：子单回报先合成父单回报
                void deliver_report(uint64_t ts_id, const order_result_t& result);
                void on_split_leg_report(uint64_t leg_id, const order_result_t& result);
                void cancel_split_order(split_order_t& split, const cancel_order_t& cancel);

            private:
                std::shared_ptr<i::sender_i> td_adapter_;

                rule_chain_t rules_;
                bool allow_close_today_ = true;
                std::shared_ptr<order_ledger_t> ledger_;
                std::shared_ptr<order_router_t> router_;

                std::map<uint64_t, order_state_t> orders_;
                std::map<uint64_t, split_order_t> split_orders_;   // 父单号 → 拆单
                std::map<uint64_t, uint64_t> split_parent_;        // 未结束的子单号 → 父单号
                std::map<uint64_t, pending_request_t> pending_requests_;
                uint64_t last_reconciled_id_ = 0;
                std::chrono::steady_clock::time_point next_reconciliation_{};

                struct suspect_order_t
                {
                    std::chrono::steady_clock::time_point since;
                    unsigned attempts = 0;
                    order_result_t last_report;
                };
                std::map<uint64_t, suspect_order_t> suspect_orders_;   // 终态回报被拒收、待核对的订单（只在工作线程触碰）

                // 只在工作线程触碰
                bool position_snapshot_applied_ = false;
                bool capital_snapshot_applied_ = false;
                bool query_capital_after_position_ = false;
                bool awaiting_position_snapshot_ = false;
                // 初始持仓快照未到（无应答或查询失败）时定时重发；未就绪期间拒绝开仓
                bool snapshot_retry_armed_ = false;
                // 启动挂单快照（外部挂单，供自成交检查）；在资金查询之后发出，避开柜台查询流控
                bool awaiting_open_orders_snapshot_ = false;
                bool query_open_orders_after_capital_ = false;
                int  open_orders_attempts_ = 0;
                std::chrono::steady_clock::time_point next_snapshot_retry_{};
                // 盘中定时查资金对账：启动资金查询有了应答之后开始
                bool capital_reported_ = false;
                bool capital_check_armed_ = false;
                std::chrono::steady_clock::time_point next_capital_check_{};

                // 订单流水与重启恢复（只在工作线程触碰）
                std::unique_ptr<order_journal_t> journal_;
                bool recovery_pending_ = false;
                std::vector<journal_order_t> recovery_candidates_;
                std::map<uint64_t, adopted_order_t> adopted_orders_;
                std::map<std::string, uint64_t> adopted_by_exch_;                  // 合约|交易所编号 → Ts 单号
                std::map<std::string, strategy_position_state_t> recovered_positions_;  // 策略名|合约 → 当日持仓
                std::vector<pending_claim_t> pending_claims_;
                std::shared_ptr<receptor_i> adopted_cancel_receptor_;   // 接管旧单撤单（EXT_ABT）的应答方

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
