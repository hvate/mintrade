/*
 * 2026 Hvate
 * All rights reserved.
 *
 * order_handler_t — 策略侧下单/撤单与回报处理的统一入口。
 *
 * 在整条 Pricer 链路中的位置：
 *   regression_t::take_md_logic / prepare_* → 本类 smart_* / gfd_limit_order / place_limit_order
 *   → trade_server_t::recv(PLC_ORD / ABT_ORD) 分配策略 local_id、过规则链与账本 → td 柜台
 *   → ORD_STS 沿 Ts→策略原路返回 → 本类 recv() 更新 position_monitor_ 与挂单表
 *   → chain_recv() 转发至下游（losswin_handler_t 或 regression_t）。
 *
 * 责任链（receptor_wchain_i，见 regression_t::setup_order_chain）：
 *   · use_losswin=false：order_handler → regression_t（only_chain_traded 默认 true，终态 ORD_STS 才 chain）
 *   · use_losswin=true ：order_handler → losswin_handler → regression_t
 *     （set_chain(..., false)：NEW/ACCEPT 也转发，供 losswin 跟踪 bracket 单）
 *
 * 配置关联（strategy_info.conf）：
 *   - trade_symbol → contract_、ticksize_（symbol_parser_t / strategy_parser_t）
 *   - exec_mode 决定 regression 调用 smart_limit / smart_market / aggressive_limit 等定价分支
 *
 * 详见 docs/SIGNAL_TO_ORDER.md、docs/TRADE_SERVER.md（local_id 映射）、
 *     regression_t.cpp::setup_order_chain、losswin_handler_t.h。
 */
#ifndef __PLOUTUS_PRICER_STRATEGY_ORDER_HANDLER_T__
#define __PLOUTUS_PRICER_STRATEGY_ORDER_HANDLER_T__

#include "position_monitor_t.h"
#include "types/market_data_t.h"
#include "protobuf/order_t.pb.h"
#include "ploutus/log/log_throttle_t.h"
#include "ploutus/interface/sender_i.h"
#include "ploutus/interface/receptor_i.h"
#include "ploutus/interface/order_owner_name_i.h"

#include <map>
#include <mutex>
#include <atomic>
#include <chrono>
#include <memory>
#include <string>
#include <vector>
#include <functional>
#include <unordered_map>
#include <unordered_set>

namespace ploutus
{
    namespace pricer
    {
        namespace strategy
        {
            /*
             * 策略合约级的下单执行器：维护 GFD 挂单表、驱动 position_monitor_、收发 Ts/Ss 消息。
             *
             * 生命周期（典型 NEXT_TICK_MR tick）：
             *   1. regression 在 PUB_MKT 后调用 smart_limit_order / gfd_limit_order
             *   2. place_limit_order → position_monitor_::on_order_placed → trade_server_::send(PLC_ORD)
             *   3. Ts 分配 local_id（纳秒时间戳），风控通过后转发 Td；拒单则 ORD_STS/REJECT+done
             *   4. recv(ORD_STS)：ACCEPT / PARTIAL 等非终态写入 bid_orders_/ask_orders_；终态移出、更新持仓并 chain_recv
             *
             * 示例（买入 1 手 GFD @3200）：
             *   place_limit_order(t, +1, 3200, GFD) → Ts local_id=1000000000
             *   ORD_STS ACCEPT local_id=1000000000 → bid_orders_[1000000000]
             *   部分成交后 FILLED done → remove_order → position_monitor_ 更新 → chain → regression
             */
            class order_handler_t : public i::receptor_wchain_i, public i::order_owner_name_i, public std::enable_shared_from_this<order_handler_t>
            {
                public:
                    typedef protobuf::place_order_t_time_condition_t time_cond_t;

                public:
                    /*
                     * 显式注入合约元数据与 position_monitor（可多个 handler 共享同一 monitor）。
                     * trade_server_：发 PLC_ORD/ABT_ORD；signal_server_：发 SUB_SYM/UNS_SYM 订阅行情。
                     */
                    order_handler_t(
                        const std::string& contract,
                        const std::string& log_tag,
                        double ticksize,
                        std::shared_ptr<position_monitor_t> position_monitor,
                        std::shared_ptr<ploutus::i::sender_i> trade_server,
                        std::shared_ptr<ploutus::i::sender_i> signal_server); 

                    /* 从 strategy_info.conf 策略名解析 trade_symbol，内部构造 position_monitor_ 后委托上一构造函数。 */
                    order_handler_t(const std::string& strategy_name, std::shared_ptr<ploutus::i::sender_i> trade_server, std::shared_ptr<ploutus::i::sender_i> signal_server);
                    ~order_handler_t(void);
                    order_handler_t(const order_handler_t&) = delete;

                    /* 向 Ss 订阅 trade_symbol 行情；回报 ACK_MKT/PUB_MKT 由本类 recv 处理。 */
                    void subscribe();

                    /* Ts 订单流水用的策略名（重启后按它认领旧单）。 */
                    std::string order_owner_name() const override { return strategy_name_; }

                    /*
                     * 向 trade_server_t 认领上次运行留下的持仓与挂单（只做一次，重复调用无效）。
                     * 须在订单链装好之后调用：认领完成后旧单的 ACCEPT 要沿链传给策略。
                     * 认领完成前 place_limit_order 直接丢弃。subscribe / subscribe_from_losswin 也会调用。
                     */
                    void recover_orders();
                    /*
                     * 策略引擎模式（见 strategy_engine_t）：此后发给 Ts 的 PLC_ORD / ABT_ORD / 认领都把 report_receptor 当回报接收者，
                     * 回报进策略回报队列、在策略线程处理；认领回调经 post 投到策略线程执行。
                     * 须在 recover_orders 和第一笔下单之前调用（new_strategy 里起线程前），之后不再改。
                     */
                    void use_strategy_engine(std::shared_ptr<i::receptor_i> report_receptor, std::function<bool(std::function<void()>)> post);
                    /* 发 UNS_SYM 并清空 market_data_ 绑定。 */
                    void unsubscribe();
                    /* IOC 限价：与 smart_market 同 _pick_price 规则，exec_mode=SMART_LIMIT 时 regression 调用。发出返回 true。 */
                    bool smart_limit_order(uint64_t timestamp, int64_t volume);
                    /*
                     * IOC 限价：_pick_price（ask1+2tick / bid1-2tick），exec_mode=SMART_MARKET 时 regression 调用。
                     * @param logical_id 见 place_limit_order
                     * @return 发出返回 true
                     */
                    bool smart_market_order(uint64_t timestamp, int64_t volume, int32_t logical_id = 0);
                    /* IOC 限价：按盘口量判断是否多跳 1 tick（大单穿透 bid/ask 深度）。发出返回 true。 */
                    bool aggressive_limit_order(uint64_t timestamp, int64_t volume);
                    /* losswin 模式下由 losswin_handler 代为订阅，receptor 指向 losswin 而非 shared_from_this。 */
                    void subscribe_from_losswin(std::shared_ptr<i::receptor_i> receptor);
                    void unsubscribe_from_losswin(std::shared_ptr<i::receptor_i> receptor);
                    /*
                     * GFD 限价：time_cond=GFD，挂单直至成交或显式撤单。
                     * @param logical_id 见 place_limit_order
                     * @return 发出返回 true
                     */
                    bool gfd_limit_order(uint64_t timestamp, int64_t volume, double price, int32_t logical_id = 0);
                    /*
                     * 设置 ORD_STS 下游链；only_chain_traded 控制 NEW/ACCEPT 是否立即 chain_recv。
                     * true（默认）：仅终态（FILLED/CANCEL/REJECT 等 done）转发，避免 regression 过早看到挂单中间态。
                     * false：losswin 场景，NEW/ACCEPT 也转发供 bracket 跟踪。
                     */
                    void set_chain(std::shared_ptr<i::receptor_i> receptor, bool only_chain_traded = true);
                    /*
                     * 发单核心：报价按当日涨跌停截（apply_price_limits），更新 position_monitor_ 理论持仓，再 trade_server_->send(PLC_ORD)。
                     * Ts 单号（回报里的 local_id）由 Ts 分配，发单时还不知道；每张单带一个本 handler 内唯一的 logical_id，
                     * Ts 在每条回报里原样带回，第一条回报按它认出是哪张单（回报先后不一定等于发单先后）。
                     * @param logical_id 调用方先用 new_logical_id() 取好的号（losswin 要在发出前登记），0 表示在这里取
                     * @return 发出返回 true；关停、重启认领未完成、柜台未登录时丢弃，返回 false
                     */
                    bool place_limit_order(uint64_t timestamp, int64_t volume, double price, time_cond_t time_cond, int32_t logical_id = 0);
                    /* 取一个新的 logical_id：本 handler 内唯一，从 1 起递增，可在任意线程调用。 */
                    int32_t new_logical_id();

                    /* 重启认领已完成（或无需认领）：此前 place_limit_order 直接丢弃，避免先发单导致恢复的持仓采纳失败。 */
                    bool recovery_done() const { return recovery_done_; }
                    /*
                     * 柜台是否已登录（Ts 转来的 TD_SESSION，或 TD_DISCONNECTED 拒单）。未登录期间 place_limit_order 直接丢弃，
                     * 理论持仓不动，登录后策略下一次计算重新发单。
                     */
                    bool td_connected() const { return td_connected_; }
                    /*
                     * 关停发单口（regression_t::shutdown 调用）：之后 place_limit_order / cancel_limit_order 直接丢弃，
                     * 回报照常记账。不可恢复。
                     */
                    void shutdown();
                    bool is_shut_down() const { return shut_down_; }
                    /* 对所有 bid_orders_ 发 ABT_ORD。 */
                    void cancel_all_bids();
                    /* 对所有 ask_orders_ 发 ABT_ORD。 */
                    void cancel_all_asks();
                    /* 撤挂单表里的全部单；已发出还没回报的单记下来，各自第一条回报到了再撤。 */
                    void cancel_all_orders();
                    /* 撤销价格严格优于 best_bid 的买单（tick 对齐比较）。 */
                    void cancel_bid_orders(double best_bid);

                    /* 撤销价格严格劣于 best_ask 的卖单。 */
                    void cancel_ask_orders(double best_ask);
                    /* 撤掉一侧（is_bid 为买）价格高于（is_greater）或低于 price 的挂单，按 tick 对齐比较。 */
                    void cancel_orders(bool is_bid, bool is_greater, double price);

                    /*
                     * 消息入口：ACK_MKT（绑定 market_data_）、PUB_MKT（刷新 mid 价）、ORD_STS（订单生命周期）。
                     * ORD_STS 处理顺序：更新挂单表 → position_monitor_ → 终态递增 order_number_ → chain_recv。
                     */
                    virtual void recv(const ploutus::protobuf::msg_t& msg) override;

                    /* 打印挂单表与 order_number_/cancel_count_。 */
                    void log();

                    /* GFD 买单表中是否存在指定价位。 */
                    bool has_bid(double bid);
                    bool has_ask(double ask);
                    bool has_bid();
                    bool has_ask();
                    bool has_order();
                    /*
                     * 最坏情况下还可能成交的买量 / 卖量（手，非负）：挂单表剩余量（含撤单中）+ 已发出、还没收到任何回报的单。
                     * theo_position 是买卖在途量的代数和，反向挂单会相互抵掉，判断还能不能下单要看这两个数。
                     */
                    int64_t open_buy_volume();
                    int64_t open_sell_volume();
                    uint64_t get_order_number();
                    uint64_t get_cancel_count();
                    uint64_t get_last_order_time();

                    position_monitor_t::position_t get_position()
                    {
                        return position_monitor_->get_position();
                    }

                    /* 还有挂着的单或已发出未确认的单。退出前判断收盘平仓走没走完用，不在发单路径上。 */
                    bool has_working_orders()
                    {
                        std::unique_lock<std::recursive_mutex> lock(mutex_);
                        return !bid_orders_.empty() || !ask_orders_.empty() || !unconfirmed_.empty();
                    }

                    void log_position()
                    {
                        position_monitor_->log(tag_);
                    }

                    void log_position(const std::string& prefix)
                    {
                        position_monitor_->log(prefix);
                    }

                    double get_ticksize();
                    std::string get_tag();
                    std::string get_strat();
                    std::string get_contract();

                    /* 按 local_id 发 ABT_ORD；单子须在挂单表里（收到过任一条非终态回报），已完结的单只打 WARN。 */
                    void cancel_limit_order(uint64_t local_id);

                private:
                    /* 终态 ORD_STS（done）时从 bid/ask 挂单表移除；表里没有这张单时返回 false。 */
                    bool remove_order(uint64_t local_id);
                    /* 非终态 ORD_STS（ACCEPT / PARTIAL…）：登记或刷新挂单表，按 target_volume 正负分 bid/ask，保留撤单中标记；新登记返回 true。 */
                    bool upsert_order(const ploutus::protobuf::order_result_t& result);
                    /* 挂单表里没有的单收到第一条回报：按 logical_id 认领未确认单；返回 true 表示确认前就被要求撤单，应立即补撤。 */
                    bool on_first_report(const ploutus::protobuf::order_result_t& result);
                    bool is_known_order(uint64_t local_id);

                private:
                    /* 已发出、还没收到任何回报的单：策略还不知道它的 Ts 单号，不在挂单表里，cancel_all_orders 撤不到。 */
                    struct unconfirmed_order_t
                    {
                        int32_t logical_id;     // 发单时取的号，Ts 在回报里带回
                        int64_t volume;         // 剩余量(remain_volume)，带符号手数（买正卖负）
                        bool    cancel_pending; // 确认前就被要求撤：第一条回报一到就撤
                    };

                    /* 本地 GFD 挂单快照；撤单与 has_bid/has_ask 查询用，IOC 单 ACCEPT 后通常很快 remove。 */
                    struct order_info_t
                    {
                        uint64_t    local_id;       // Ts 分配的策略 local_id，与 ORD_STS.local_id 一致
                        std::string exchange_id;    // ACCEPT 后柜台单号，ABT_ORD 必填
                        int64_t     volume;         // 剩余量（remain_volume）
                        double      price;          // 目标价（target_px）
                        int64_t     stat;           // -1 表示已发起撤单（cancel_limit_order 发 ABT 时置位）
                    };
                    
                private:
                    // --- ORD_STS 各阶段处理（由 recv 分派） ---
                    void on_ord_new(const ploutus::protobuf::msg_t& msg, const ploutus::protobuf::order_result_t& result);
                    void on_ord_reject(const ploutus::protobuf::msg_t& msg, const ploutus::protobuf::order_result_t& result);
                    void on_td_session(const ploutus::protobuf::td_session_t& session);
                    void set_td_connected(bool connected, const char* state);
                    void on_ord_accept(const ploutus::protobuf::msg_t& msg, const ploutus::protobuf::order_result_t& result);
                    void on_ord_terminal(const ploutus::protobuf::msg_t& msg, const ploutus::protobuf::order_result_t& result);
                    void on_ord_cancel_rejected(const ploutus::protobuf::msg_t& msg, const ploutus::protobuf::order_result_t& result);
                    /* 成交 / 撤单量记入 position_monitor_，有成交时打 [commission] 日志（本笔手续费、算式、累计）。 */
                    void record_trade(const ploutus::protobuf::order_result_t& result, int64_t filled_volume, int64_t cancel_volume, double fill_price);

                    /* 拒单回报（NEW 即完结 / REJECT）的公共收尾：回滚理论持仓、结清未确认计数、计数、刷新浮盈、chain_recv。 */
                    void settle_rejected(const ploutus::protobuf::msg_t& msg, const ploutus::protobuf::order_result_t& result, bool own_order);

                    // --- 公共小工具 ---
                    void update_price_if_ready();
                    std::string format_last_md_time() const;
                    void reset_order_stat(uint64_t local_id);
                    bool is_duplicate_result(const ploutus::protobuf::order_result_t& result);
                    /* 向 Ss 发 SUB_SYM / UNS_SYM，行情推给 receptor；Ss 已释放时只打错误日志。 */
                    void subscribe_market(std::shared_ptr<i::receptor_i> receptor);
                    void unsubscribe_market(std::shared_ptr<i::receptor_i> receptor);
                    void send_to_signal_server(ploutus::protobuf::msg_t& msg, std::shared_ptr<i::receptor_i> receptor);
                    /* 发给 Ts 时带的回报接收者：策略引擎的回报口，没有引擎时是自己。 */
                    std::shared_ptr<i::receptor_i> report_receptor();
                    /* 在买卖两张挂单表里找这张单；调用方须持 mutex_。 */
                    order_info_t* find_order_no_lock(uint64_t local_id);
                    /* 撤 is_bid 一侧挂单表里 pred 为真的单：锁内收集单号，放锁后逐笔 cancel_limit_order。 */
                    void cancel_where(bool is_bid, const std::function<bool(const order_info_t&)>& pred);
                    /* is_bid 一侧挂单表里是否有 pred 为真的单。 */
                    bool any_order(bool is_bid, const std::function<bool(const order_info_t&)>& pred);
                    /* 价格换成 tick 数：挂单价之间按 tick 对齐比较。 */
                    double ticks(double price) const;
                    /*
                     * 按行情里的当日涨跌停截报价：买价不高于涨停、卖价不低于跌停，另一侧越界的不动（交给 Ts 拒）。
                     * 涨跌停和上次发给 Ts 的不同时先发 PRC_LMT，Ts 在这笔单之前更新。行情没有可用的涨跌停时原样返回。
                     */
                    double apply_price_limits(int64_t volume, double price);


                private:
                    double ticksize_;                         // 定价与 cancel/has_* 的 tick 对齐
                    std::string tag_;                         // 日志前缀 "[order_handler:<strat>]"
                    std::string price_log_prefix_;            // 每条 PUB_MKT 打持仓日志的前缀；构造时拼好，免得每个 tick 分配
                    std::string contract_;                    // symbol_parser 合约名，PLC_ORD.contract
                    std::string strategy_name_;               // strategy_info.conf 策略名，日志与 Ts 注册
                    std::recursive_mutex mutex_;              // 保护 bid_orders_/ask_orders_、reject_logs_
                    // [order_rejected] 日志按拒单原因限频：被拒后每个 tick 重发同样的单时 10 秒内只打一条
                    ploutus::log::log_throttle_t<int> reject_logs_{ std::chrono::seconds(10) };
                    std::map<uint64_t, order_info_t> bid_orders_;  // local_id → 买单（volume>0 侧）
                    std::map<uint64_t, order_info_t> ask_orders_;  // local_id → 卖单
                    // 完全相同的重复 ORD_STS 只处理一次。在途订单保留全部回报签名，
                    // 完结后只保留最后一条，内存随订单数而非回报数增长。
                    std::map<uint64_t, std::unordered_set<std::string>> active_result_sigs_;
                    std::unordered_map<uint64_t, std::string> done_result_sig_;
                    // 以下都受 mutex_ 保护。
                    // 未确认单按发单先后排；同时在途的通常只有几张，顺序查找比哈希表快，预留后发单不再分配内存
                    std::vector<unconfirmed_order_t> unconfirmed_;
                    int64_t unconfirmed_buy_{0};             // 未确认买单手数之和，非负
                    int64_t unconfirmed_sell_{0};            // 未确认卖单手数之和，非负
                    double sent_max_price_{0.0};             // 最近发给 Ts 的涨停价
                    double sent_min_price_{0.0};             // 最近发给 Ts 的跌停价
                    bool logical_id_missing_logged_{false};  // 已打过"回报不带 logical_id"的 WARN
                    std::unordered_set<uint64_t> recovered_ids_;  // 重启接管的旧单：它们的回报不计入未确认数
                    std::atomic<uint32_t> logical_id_seq_{0};     // new_logical_id 的计数
                    std::weak_ptr<ploutus::i::sender_i> signal_server_;    // 发 SUB_SYM/UNS_SYM
                    std::shared_ptr<ploutus::i::sender_i> trade_server_;   // 发 PLC_ORD/ABT_ORD，通常为 trade_server_t
                    std::shared_ptr<position_monitor_t> position_monitor_; // 理论 / 实际持仓与盈亏，regression 读 get_position()
                    std::shared_ptr<i::receptor_i> report_receptor_;       // 策略引擎模式下 Ts 回报的接收者；为空时用自己
                    std::function<bool(std::function<void()>)> post_job_;  // 策略引擎模式下把认领回调投到策略线程；为空时在 Ts 线程直接执行

                private:
                    types::market_data_t* market_data_{nullptr}; // ACK_MKT 绑定，定价与 recv 时间戳来源
                    std::atomic<uint64_t> order_number_;         // 已完结订单计数（done 时递增），日志 orderNum
                    std::atomic<uint64_t> cancel_count_;         // cancel_limit_order 调用次数
                    std::atomic<bool> only_chain_traded_;        // 见 set_chain；控制 NEW/ACCEPT 是否 chain_recv
                    std::atomic<uint64_t> last_order_time_;      // 最近一次 place_limit_order 的 timestamp（纳秒）
                    std::atomic<bool> orders_recovered_{false};  // recover_orders 已发起
                    std::atomic<bool> recovery_done_{true};      // 认领完成前为 false，期间不发新单
                    std::atomic<bool> recovery_wait_logged_{false};
                    std::atomic<bool> td_connected_{true};          // 见 td_connected()
                    std::atomic<bool> td_pause_logged_{false};      // 本次断线已打过丢单日志
                    std::atomic<bool> shut_down_{false};            // 见 shutdown()
                    std::atomic<bool> shut_down_logged_{false};     // 关停后丢单日志只打一次
            };
        }
    }
}
#endif
