/*
 * 2026 Hvate
 * All rights reserved.
 *
 * trade_server_t.h — Ts 编排层：规则链、唯一账本与回报路由（Actor / 单写者）。
 * 公开接口保持稳定（Python mkt.cpp 依赖 init_query / reload_config /
 * reload_position / log_position / reset_margin，签名不得改）。
 *
 * 并发模型（路线 A）：
 *   - 所有 public 入口只把「命令」投递到 actor_t，立即返回；
 *   - 唯一工作线程串行执行命令和定时任务：改状态 + 调 td_adapter_->send / receptor->recv；
 *   - 无业务锁、无锁内回调、无跨线程状态竞争；策略在回调里再 send 只是再投一条命令。
 *   - 进程退出前由 runtime::engine_t（或调用方自己）调 shutdown() 在调用方线程 join 工作线程。
 */
#ifndef __PLOUTUS_OMS_TRADE_SERVER_T__
#define __PLOUTUS_OMS_TRADE_SERVER_T__

#include "ploutus/runtime/actor_t.h"
#include "ploutus/log/log_throttle_t.h"
#include "ploutus/monitor/alert_center_t.h"
#include "ploutus/trade/risk/order_rules_t.h"
#include "ploutus/trade/risk/account_guard_t.h"
#include "ploutus/trade/ledger/order_types_t.h"
#include "ploutus/trade/ledger/order_ledger_t.h"

#include "ploutus/trade/order/split_order_t.h"
#include "ploutus/trade/order/order_router_t.h"
#include "ploutus/trade/order/order_manager_t.h"
#include "ploutus/trade/order/order_journal_t.h"

#include "protobuf/msg_t.h"
#include "protobuf/order_t.pb.h"
#include "protobuf/query_t.pb.h"
#include "ploutus/interface/sender_i.h"
#include "ploutus/interface/receptor_i.h"
#include "ploutus/interface/lifecycle_i.h"
#include "ploutus/interface/order_ref_source_i.h"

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
#include <utility>
#include <optional>
#include <functional>
#include <condition_variable>

namespace ploutus
{
    namespace trade
    {
        using ploutus::protobuf::td_session_t;
        using ploutus::protobuf::place_order_t;
        using ploutus::protobuf::query_order_t;
        using ploutus::protobuf::cancel_order_t;
        using ploutus::protobuf::order_result_t;
        using ploutus::protobuf::query_position_t;
        using ploutus::protobuf::query_placeorder_t;
        using ploutus::protobuf::batch_place_order_t;
        using ploutus::protobuf::query_customercapital_t;

        /*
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

        /* 账户状态视图（Account State）：Ts 工作线程上一次取齐的副本，供运维查看、监控和测试，取的时候不打断交易。 */
        struct account_state_t
        {
            std::string source;                         // 告警来源名（"ts:<账户>"）
            std::string trading_day;                    // 柜台交易日；还没登录或柜台不给时为空
            td_session_t::state_t td_state = td_session_t::LOGGED_IN;   // 柜台连接状态
            account_guard_t::status_t guard;            // 停止交易、当日盈亏、各合约报撤单笔数
            ledger_state_t ledger;                      // 持仓、保证金、在途订单数
            std::size_t live_orders = 0;                // Ts 在管的订单（含接管的旧单）
            std::size_t pending_requests = 0;           // 发送结果未知、等查单核对的请求
            std::size_t unresolved_orders = 0;          // 终态回报对不上、待核对的订单
            std::size_t adopted_orders = 0;             // 重启接管、仍在挂的旧单
            bool position_snapshot_ready = false;       // 启动持仓快照已用上
            bool capital_snapshot_ready = false;        // 启动资金快照已用上
            bool margin_mismatch = false;               // 资金对账：保证金对不上（告警中）
            bool headroom_shortfall = false;            // 资金对账：本地余量超过柜台可用（告警中）
            bool position_mismatch = false;             // 持仓对账：数量对不上（告警中）
        };

        class trade_server_t : public i::sender_i, public i::receptor_i, public i::lifecycle_i
        {
            public:
                using claim_callback_t = std::function<void(const recovered_owner_state_t&)>;

                /*
                 * 风控配置取自全局配置（risk.conf / symbol），单账户进程用这个。
                 * account_name：账户名，非空时 Ts 和账本、账户关卡的日志标签带上它（如 "[trade_server:account_a]"），
                 * 告警来源设成 "ts:<账户名>"；一个进程跑多个账户时靠它分清日志。
                 */
                static std::shared_ptr<trade_server_t> new_trade_server(std::shared_ptr<i::sender_i> td, bool allow_close_today = true,
                    const std::string& account_name = {});
                /*
                 * 风控配置由 risk_config 提供：构造时取一次，reload_config() / reload_position() 时再取。
                 * 一个进程跑多个账户时每个 Ts 给自己的来源，如 [path] { return risk_config_t::from_file(path); }。
                 * account_name 同 new_trade_server。
                 */
                static std::shared_ptr<trade_server_t> new_trade_server_with_config(std::shared_ptr<i::sender_i> td,
                    risk_config_source_t risk_config, bool allow_close_today = true, const std::string& account_name = {});
                ~trade_server_t();

                trade_server_t(const trade_server_t&) = delete;
                trade_server_t& operator = (const trade_server_t&) = delete;

                void init_query();
                /* 从配置来源重新取风控配置并生效 */
                void reload_config();
                /* 直接换成给定的风控配置 */
                void reload_config(const risk_config_t& config);
                /* 从配置来源重新取启动持仓并灌入账本 */
                void reload_position();
                void reset_margin(long diff);
                /* 在 Ts 工作线程把该合约的账本持仓、在途与保证金打到日志（运维排查用） */
                void log_position(const std::string& contract);
                /*
                 * 当日涨跌停（来自行情），优先于配置里的；无效值清掉该合约的、回到配置值。规则链拒掉界外价格。
                 * 策略经 order_handler_t 发 PRC_LMT 走的也是这里。
                 */
                void update_price_limits(const std::string& contract, double max_price, double min_price);
                int64_t strategy_inflight_volume(const std::string& contract, std::shared_ptr<receptor_i> receptor);
                strategy_position_state_t strategy_position(const std::string& contract, std::shared_ptr<receptor_i> receptor);

                bool has_receptor_for_test(const uint64_t id);

                /* 返回入队的系统订单号，策略仍通过 ORD_STS 获知风控和柜台结果。 */
                uint64_t submit_order(const place_order_t& order, std::shared_ptr<receptor_i> receptor);
                using pending_request_t = order_manager_t::pending_request_t;
                std::map<uint64_t, pending_request_t> pending_requests();

                virtual void recv(const protobuf::msg_t& msg) override final;
                virtual void send(protobuf::msg_t& msg, std::shared_ptr<receptor_i> receptor) final;

                /* 阻塞至 mailbox 清空（单测 / 关停前对齐用；不得在工作线程调用）。 */
                void wait_idle();

                /*
                 * 关停：不再接受新命令（之后的下单记 ERROR 丢弃，柜台回报不再处理），定时任务作废；
                 * 已入队的命令执行完后在调用方线程 join 工作线程。幂等；在工作线程上调用抛 std::logic_error。
                 */
                void shutdown() override;

                /*
                 * 打开订单流水文件（每个账户每个交易日一个），须在 init_query 和第一笔下单之前调用。
                 * 读回上次运行的记录：Ts 单号从其中最大值之后继续编号；
                 * 仍未完结的订单在挂单快照到达后与柜台核对，仍在挂的接管过来等策略认领。
                 * 阻塞到读回完成；不得在工作线程调用。
                 */
                bool open_journal(const std::string& path);

                /*
                 * 按柜台交易日打开订单流水 dir/orders_<account>_<交易日>.log（目录须已存在），读回规则同 open_journal。
                 * 交易日取 Td 登录时推来的（CTP TradingDay，夜盘属于下一个交易日），还没登录就等，最多等 wait。
                 * 之后柜台换交易日重新登录时自动换到新交易日的文件，报单 / 撤单笔数从新文件算起。
                 * 返回打开的路径；等不到交易日（Td 不推交易日的柜台也是）或打不开返回空串。
                 * 阻塞；不得在工作线程调用。
                 */
                std::string open_daily_journal(const std::string& dir, const std::string& account, std::chrono::milliseconds wait);

                /*
                 * 策略按名字认领上次运行留下的订单和当日持仓。
                 * 挂单核对完成后在 Ts 工作线程回调 on_claimed，随后向 receptor 逐笔推送接管订单的 ACCEPT。
                 * 未打开流水时立即回调空状态。
                 */
                void claim_orders(const std::string& owner, const std::string& contract,
                    std::shared_ptr<receptor_i> receptor, claim_callback_t on_claimed);

                /*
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

                /*
                 * 人工结单：向柜台确认订单已结束后，按柜台的累计成交把它结掉，账本释放在途占用，策略收到终态回报。
                 * filled_lots 为不带符号的累计成交手数，须在「账本已确认成交」到「委托量 − 已确认撤单」之间；
                 * 比账本已确认的多出成交时必须给 avg_filled_px（整单成交均价），否则沿用已知均价。
                 * 成交等于委托量时回 FILLED，否则回 CANCEL。订单不在挂、手数越界或缺均价时返回 false 并打 ERROR。
                 * 只用于确实已经结束的订单：结单后柜台若再来这张单的回报，会因找不到订单被丢弃。
                 */
                bool force_complete_order(uint64_t ts_id, int64_t filled_lots, double avg_filled_px = NAN);

                /*
                 * 账户级关卡（account_guard_t，限额见 risk.conf）：
                 * halt_trading 停止交易：撤掉 Ts 的所有挂单（含接管的旧单），之后只接受纯平仓，含开仓量的单拒 TRADING_HALTED；
                 * 已在停止状态时再调一次只会再撤一遍挂单。当日亏损达到 max_daily_loss 时 Ts 自动停止，效果相同。
                 * resume_trading 恢复。亏损熔断后要恢复，先调大 max_daily_loss 并 reload_config，否则下一次资金查询会再停。
                 */
                void halt_trading(const std::string& reason);
                void resume_trading();
                /* 停止状态、当日盈亏和按合约的报单 / 撤单笔数 */
                account_guard_t::status_t account_status();

                /*
                 * 柜台连接状态（Td 实现 td_session_source_i 时由它推送，否则一直视为已登录）。
                 * 不是 LOGGED_IN 时新单拒 TD_DISCONNECTED；状态变化转发给下过单的策略（TD_SESSION）。
                 * 断线后重新登录：在挂的单逐笔向柜台查一遍（断线期间的回报柜台不补推），并再查一次资金对账。
                 */
                td_session_t::state_t td_session_state();

                /* 柜台最近一次登录给的交易日 YYYYMMDD；还没登录或柜台不给时为空 */
                std::string td_trading_day();

                /*
                 * 告警来源名，报到 monitor::alert_center_t 的告警都带上它（source 字段）。默认 "ts"；
                 * 构造时给了账户名则为 "ts:<账户名>"；都没设过时 open_daily_journal 自动设成 "ts:<账户>"。一个进程跑多个账户时各 Ts 用不同的名字。
                 * 告警码：td_disconnected / td_logged_in、trading_halted / trading_resumed、request_outcome_unknown、
                 * order_report_inconsistent / order_unresolved、margin_mismatch / headroom_shortfall（及对应 _cleared）、
                 * position_mismatch / position_mismatch_cleared、recovery_mismatch、journal_open_failed。
                 */
                void set_alert_source(const std::string& source);

                /* 账户状态视图：在工作线程上取齐后返回副本。不得在工作线程调用。 */
                account_state_t account_state();

            private:
                class td_receptor_t;

                using order_state_t = order_manager_t::order_state_t;

                /* 重启接管的旧单：Td 没有它的跟踪记录，回报走外部委托路径，撤单走 EXT_ABT */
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

                trade_server_t(std::shared_ptr<i::sender_i> td, risk_config_source_t risk_config, bool allow_close_today,
                               const std::string& account_name);

                /* 公开句柄释放时调用；可能在工作线程上（此时只能分离线程），所以进程退出前要先 shutdown() */
                void stop();
                bool post(std::function<void()> job);
                /* 在工作线程上执行 fn 并返回其结果（见 actor_t::call） */
                template <typename F>
                auto call_on_worker(F fn) -> decltype(fn())
                {
                    return actor_.call(std::move(fn));
                }
                void post_order_report(uint64_t ts_id, const order_result_t& report);
                void post_external_order_report(const order_result_t& report);
                /* 有发送结果不明或待核对的订单时，按 when 布置下一次查单；已布置的不提前（force 时改到 when） */
                void arm_reconciliation(std::chrono::steady_clock::time_point when, bool force = false);
                void run_reconciliation();
                void reconcile_next_order();
                void retry_snapshots();
                void arm_snapshot_retry(std::chrono::steady_clock::duration delay);

                // —— 以下只在工作线程执行（无锁）——
                void apply_risk_config(const risk_config_t& config);
                void request_initial_position_snapshot();
                void request_capital_snapshot();
                /* 按 risk.conf capital_check_seconds 布置下一次盘中资金查询；为 0 或启动资金查询还没应答时不布置。 */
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
                /* 记一行 place 并落盘；td_id 非 0 时连同预取的柜台单号和会话一起记 */
                void journal_place(uint64_t id, const place_order_t& order, const std::shared_ptr<receptor_i>& owner, uint64_t td_id,
                    const std::string& session);
                void handle_order_report(uint64_t ts_id, const order_result_t& result);
                /* 账本校验并落账、记流水、转发策略；账本拒收时返回 false，不做其他处理 */
                bool apply_order_report(uint64_t ts_id, order_state_t& order, const order_result_t& td_report);
                void on_rejected_report(uint64_t ts_id, const order_result_t& td_report);
                bool force_complete_now(uint64_t ts_id, int64_t filled_lots, double avg_filled_px);
                unresolved_order_t describe_unresolved(uint64_t ts_id) const;
                void on_position_report(const query_position_t& position);
                void on_capital_report(const query_customercapital_t& capital);
                /* 资金对账结果转成告警：超差连续两次报 warning，恢复报 info */
                void on_capital_checked(const order_ledger_t::capital_check_t& check);
                /*
                 * 按 risk.conf position_check_seconds 布置下一次盘中持仓查询；为 0 或启动持仓快照还没用上时不布置。
                 * first 为真（启动快照刚用上、改了配置）时多等半个间隔，和紧跟在持仓快照后面的资金查询错开，避开柜台查询流控。
                 */
                void schedule_position_check(bool first = false);
                void run_position_check();
                /* 持仓对账结果转成告警：有合约连续两次对不上报 critical，全部对上后报 info */
                void on_position_checked(const order_ledger_t::position_check_t& check);
                void on_session_report(const td_session_t& session);
                /* 登录推来的交易日：和上次不同时换交易日（笔数重算，按交易日开的流水换文件） */
                void on_trading_day(const std::string& day);
                void reconcile_after_login();
                /*
                 * 读回一份流水并换成当前流水：续编单号、各策略当日持仓、各合约已发笔数。
                 * recover 为真时（启动）笔数取较大值，未完结订单等挂单快照核对；为假时（换交易日）笔数直接换成新文件的。
                 */
                bool load_journal(const std::string& path, bool recover);
                /* 下过单 / 认领过的策略接收方，连接状态变化时通知 */
                void remember_session_listener(const std::shared_ptr<receptor_i>& receptor);
                void notify_session_listeners(const td_session_t& session);
                void forward_query(query_order_t& query, std::shared_ptr<receptor_i> receptor);
                void handle_cancel_request(cancel_order_t& cancel, std::shared_ptr<receptor_i> receptor, bool external);
                void send_to_td(uint64_t ts_id, protobuf::msg_t& request, const order_state_t& context);
                void send_cancel(uint64_t ts_id, const cancel_order_t& cancel, order_state_t& context);
                void place_order(uint64_t ts_id, place_order_t& order, const std::shared_ptr<receptor_i>& receptor);

                /* 规则链准入；拒单时直接回 REJECT 给 receptor 并返回空 */
                std::optional<decision_t> admit_order(const place_order_t& order, uint64_t id, const std::shared_ptr<receptor_i>& receptor);
                /*
                 * 登记一笔要发给柜台的订单：账本、流水、柜台回报接收方。
                 * Td 能预取柜台单号时先取号绑进账本，写进 order.td_ref，和下单写在同一行流水里（只落盘一次）。
                 */
                order_state_t& track_order(uint64_t id, place_order_t& order, const decision_t& decision, uint64_t now,
                    const std::shared_ptr<receptor_i>& owner);
                void place_split_order(uint64_t parent_id, const place_order_t& order, const decision_t& decision, uint64_t now,
                    const std::shared_ptr<receptor_i>& receptor, const std::shared_ptr<receptor_i>& owner);
                /* 账本已接受的回报交给策略：子单（parent_id 非 0）回报先合成父单回报 */
                void deliver_report(uint64_t ts_id, uint64_t parent_id, const order_result_t& result);
                void cancel_split_order(const split_order_t& split, const cancel_order_t& cancel);
                /* 撤单发往柜台前：计入撤单笔数并记流水 */
                void note_cancel_sent(uint64_t ts_id, const std::string& contract);
                /* 停止交易后撤掉所有挂单 */
                void on_trading_halted();
                /* 以本 Ts 的来源名报一条告警（工作线程上调用） */
                void alert(monitor::severity_t severity, const char* code, std::string message);

                void send_external_cancel_to_td(cancel_order_t& cancel, const std::shared_ptr<receptor_i>& recepto);

            private:
                std::string tag_ = "[trade_server]";              // 日志标签，构造时带上账户名，之后不变
                std::shared_ptr<i::sender_i> td_adapter_;
                i::order_ref_source_i* order_refs_ = nullptr;     // td_adapter_ 能预取柜台单号时指向它，否则为空
                std::string reserved_session_;                    // 预取单号时取回的会话，只在工作线程用，复用不重新分配
                risk_config_source_t risk_config_source_;

                rule_chain_t rules_;
                bool allow_close_today_ = true;
                std::shared_ptr<order_ledger_t> ledger_;
                std::shared_ptr<order_router_t> router_;
                account_guard_t guard_;
                // 柜台连接状态（只在工作线程触碰）；Td 不推状态时一直是 LOGGED_IN
                td_session_t::state_t td_state_ = td_session_t::LOGGED_IN;
                std::map<const receptor_i*, std::weak_ptr<receptor_i>> session_listeners_;

                // 在管订单、拆单、发送结果未知的请求、待核对的订单（只在工作线程触碰）
                order_manager_t orders_;
                std::chrono::steady_clock::time_point next_reconciliation_{};   // 下一次查单核对的时间（每 3 秒一笔）

                // 只在工作线程触碰
                bool position_snapshot_applied_ = false;
                bool capital_snapshot_applied_ = false;
                bool query_capital_after_position_ = false;
                bool awaiting_position_snapshot_ = false;
                // 初始持仓快照未到（无应答或查询失败）时定时重发（actor 定时任务 snapshot_retry）；未就绪期间拒绝开仓
                // 启动挂单快照（外部挂单，供自成交检查）；在资金查询之后发出，避开柜台查询流控
                bool awaiting_open_orders_snapshot_ = false;
                bool query_open_orders_after_capital_ = false;
                int  open_orders_attempts_ = 0;
                // 盘中定时查资金对账（actor 定时任务 capital_check）：启动资金查询有了应答之后开始
                bool capital_reported_ = false;
                // 资金对账告警是否在报警状态（恢复时报一条 _cleared）
                bool margin_alert_active_ = false;
                bool headroom_alert_active_ = false;
                bool position_alert_active_ = false;    // 持仓对账告警中

                // 准入拒单日志按（合约，原因）限频：每 10 秒最多一条，带出压掉的条数（只在工作线程触碰）
                ploutus::log::log_throttle_t<std::pair<std::string, int>> reject_logs_{ std::chrono::seconds(10) };

                // 告警来源名（只在工作线程触碰）；alert_source_set_ 为真表示调用方设过，open_daily_journal 不再改
                std::string alert_source_ = "ts";
                bool alert_source_set_ = false;

                // 订单流水与重启恢复（只在工作线程触碰）
                std::unique_ptr<order_journal_t> journal_;
                std::string journal_dir_;       // open_daily_journal 的目录和账户；为空表示流水不跟交易日换文件
                std::string journal_account_;
                std::string td_trading_day_;    // 柜台最近一次登录给的交易日；为空表示还没登录或柜台不给
                bool recovery_pending_ = false;
                std::vector<journal_order_t> recovery_candidates_;
                std::map<uint64_t, adopted_order_t> adopted_orders_;
                std::map<std::string, uint64_t> adopted_by_exch_;                       // 合约|交易所编号 → Ts 单号
                std::map<std::string, strategy_position_state_t> recovered_positions_;  // 策略名|合约 → 当日持仓
                std::vector<pending_claim_t> pending_claims_;
                std::shared_ptr<receptor_i> adopted_cancel_receptor_;   // 接管旧单撤单（EXT_ABT）的应答方

                std::weak_ptr<trade_server_t> self_weak_;
                std::shared_ptr<receptor_i> snapshot_receptor_;

                // 工作线程和定时任务；放在最后，析构时最先停下
                runtime::actor_t actor_{ "[trade_server]" };

        };

    } // namespace trade
} // namespace ploutus

#endif
