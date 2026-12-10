/*
 * 2026 Hvate
 * All rights reserved.
 *
 * losswin_handler_t — bracket 止盈止损单管理，插在 order_handler 与 regression 之间。
 *
 * use_losswin=true 时 setup_order_chain：order_handler → losswin → regression。
 * 跟踪 target/profit/loss 关联单，recv(ORD_STS) 触发补单或 flatten。
 * 详见 order_handler_t.h 责任链说明、docs/SIGNAL_TO_ORDER.md。
 */
#ifndef __PLOUTUS_PRICER_STRATEGY_LOSSWIN_HANDLER_T__
#define __PLOUTUS_PRICER_STRATEGY_LOSSWIN_HANDLER_T__

#include "order_handler_t.h"
#include "types/market_data_t.h"
#include "protobuf/order_t.pb.h"
#include "ploutus/interface/receptor_i.h"

#include <map>
#include <set>
#include <mutex>
#include <deque>
#include <queue>
#include <atomic>
#include <memory>
#include <vector>
#include <unordered_map>

namespace ploutus
{
    namespace pricer
    {
        namespace strategy
        {
            /**
            * 止盈止损处理器：receptor_wchain_i，NEW/ACCEPT 也 chain 供 regression 跟踪 bracket。
            *
            * 生命周期：place_limit_order 建 record → ORD_STS 更新 → 触发 profit/loss/flat 子单。
            *
            * 锁与发单：mutex_ 内只改状态，下单 / 撤单先记进 outbox_，放锁后由 flush_orders 发出。
            * 持锁调 order_handler 会和柜台锁（如 FTDC plc_mutex_，持锁回调 NEW 进来）形成锁序环。
            * NEW 回报按 pending_keys_ 的先后绑定，所以真正发单的顺序必须与登记顺序一致：
            * 同一时刻只有一个线程在发，其它线程（或发单时同步回调进来的本线程）登记的单交给它按序发完。
            */
            class losswin_handler_t : public i::receptor_wchain_i, public std::enable_shared_from_this<losswin_handler_t>
            {
                private:
                    /** 单笔 bracket 组：target + profit/loss 关联单及 Ts local_id/rid 映射。 */
                    struct record_t
                    {
                        uint64_t rid = 0;                // 组内关联键；同 bracket 各腿共享，dual_unique_index 反查用
                        uint64_t lid = 0;                // 本腿 Ts 分配的策略 local_id
                        bool     is_term = false;        // 是否 flatten/终止腿（非 target/profit/loss 主逻辑）
                        bool     is_profit = false;      // true 止盈腿；false 为止损或 target 主单
                        bool     is_stopped = false;     // 已发起撤单（stop_order 标记）
                        bool     is_market = false;      // 主单是否 IOC/市价路径（影响 flat 定价）
                        int64_t  volume = 0;             // 剩余目标量（手）；回报后递减
                        double   target_px = 0.0;        // 主单目标价
                        double   profit_px = 0.0;        // 止盈限价
                        double   loss_px = 0.0;          // 止损限价
                        std::vector<uint64_t> related_ids;         // 同组其他腿 local_id 列表
                        ploutus::protobuf::order_result_t result;  // 合并后的柜台回报快照
                    };

                public:
                    /** 一组 bracket 单的价位/数量快照，供 log_summary 输出。 */
                    struct order_stat_t
                    {
                        double target_px;
                        double target_qty;
                        double profit_px;
                        double profit_qty;
                        double flat_px;
                        double flat_qty;
                    };

                    /** @param order_handler 实际发单的 order_handler_t；本类代其 subscribe 并 chain ORD_STS。 */
                    explicit losswin_handler_t(std::shared_ptr<order_handler_t> order_handler);
                    /** 同上，multiplier 用于 PnL/价位 tick 换算。 */
                    losswin_handler_t(std::shared_ptr<order_handler_t> order_handler, double multiplier);
                    /** 按 (order_handler 实例, key) 缓存 losswin（同策略共享 bracket 状态）；只存 weak_ptr。 */
                    static std::shared_ptr<losswin_handler_t> get_losswin(const std::string& key, std::shared_ptr<order_handler_t> order_handler);

                    ~losswin_handler_t();
                    losswin_handler_t(const losswin_handler_t&) = delete;
                    losswin_handler_t& operator=(const losswin_handler_t&) = delete;

                    /** 经 order_handler 向 Ss 订阅 trade_symbol。 */
                    void subscribe();
                    /** 经 order_handler 退订行情。 */
                    void unsubscribe();
                    /**
                     * 下 target GFD + 关联 profit/loss 限价单。
                     * @return 主单 local_id（Ts 分配）
                    */
                    uint64_t place_limit_order(uint64_t timestamp, int64_t volume, double target_px, double profit_px, double loss_px);

                    /** IOC 主单 + profit/loss bracket；定价由 order_handler smart_market 规则。 */
                    uint64_t place_market_order(uint64_t timestamp, int64_t volume, double profit_px, double loss_px);

                    /** 已有成交价位，仅补 profit/loss 腿（win 侧）。 */
                    uint64_t place_win_order(uint64_t timestamp, int64_t volume, double filled_price, double profit_px, double loss_px);
                    /** 已有成交价位，仅补 loss 腿。 */
                    uint64_t place_loss_order(uint64_t timestamp, int64_t volume, double filled_px, double loss_px);

                    /**
                     * 按 adjust[5] 五档价位批量下 bracket 组；order_id 输出各单 local_id。
                     * @param adjust 由 utils::init_adjust 填充的目标/止盈/止损价位数组
                    */
                    void place_adjust_orders(uint64_t timestamp, int64_t volume, double target_px, double take_profit, double stop_loss, double ticksize, double (&adjust)[5], std::vector<uint64_t>& order_id, const std::string& tag);
                    /** 撤销指定 local_id 及其关联 profit/loss 单。 */
                    void stop_order(uint64_t local_id);
                    /** 设置 term_ticks_：N tick 后强制 flatten 全部 bracket。 */
                    void terminate(uint64_t ticks);
                    /** 按 base_id 列表汇总各组 order_stat_t 并写日志。 */
                    void log_summary(std::vector<uint64_t>& base_id);
                    std::shared_ptr<order_handler_t> get_order_handler();
                    /** 导出指定 local_id 的 order_stat_t（含已 remove 的缓存）。 */
                    void log_order(uint64_t local_id, order_stat_t& stat);
                    /**
                     * ORD_STS 入口：更新 records_，触发 profit/loss/flat；
                     * chain_recv 转发至 regression（含 NEW/ACCEPT）。
                    */
                    virtual void recv(const ploutus::protobuf::msg_t& msg) override;

                private:
                    /** 主单成交后下 flatten 单（市价或限价，视 record 状态）。 */
                    void place_flat(const record_t& base, int64_t volume);
                    /** 下止盈腿。 */
                    void place_profit(const record_t& base, int64_t volume);
                    /** term_ticks_ 到期：批量 flatten 所有未终止 record。 */
                    void place_terminate(void);
                    void stop_order_nolock(uint64_t local_id);
                    /** 该 local_id 对应 bracket 是否已全部终态。 */
                    void remove_order(uint64_t local_id);
                    bool is_order_done(uint64_t local_id);
                    /** 检查是否需补 flat 单（如 profit 已成交但 target 仍有量）。 */
                    void check_and_flat_order(uint64_t local_id);
                    /** 计算某 local_id 关联组的净持仓量。 */
                    int64_t calc_order_position(uint64_t local_id);

                    void handle_market();
                    /** 待发的下单 / 撤单动作；持 mutex_ 时只登记，放锁后 flush_orders 发出。 */
                    struct action_t
                    {
                        enum kind_t { MARKET, GFD, IOC, CANCEL };
                        kind_t   kind = MARKET;
                        uint64_t timestamp = 0;
                        int64_t  volume = 0;
                        double   price = 0;
                        uint64_t order_id = 0;   // CANCEL：要撤的 Ts local_id
                    };
                    /** 登记一笔下单：pending 与 outbox 同在 mutex_ 内入队，保证两边顺序一致。须持 mutex_。 */
                    void queue_order(record_t record, action_t::kind_t kind, uint64_t timestamp, int64_t volume, double price);
                    /** 登记撤单。须持 mutex_。 */
                    void queue_cancel(uint64_t order_id);
                    /** 发出 outbox_ 里的动作；调用方不能持 mutex_。已有线程在发时直接返回，由它发完。 */
                    void flush_orders();
                    /** 登记已发出、待 NEW 回报绑定 rid 的单。 */
                    void enqueue_pending(record_t record);
                    /** 第一条回报不是 NEW 时（经 Ts 下单）用它绑定 pending 单。 */
                    void bind_if_first_report(const ploutus::protobuf::order_result_t& result);
                    void handle_new_order(const ploutus::protobuf::order_result_t& result);
                    /** 合并柜台回报到 local_result；@return 是否应继续处理。 */
                    bool handle_result(const ploutus::protobuf::order_result_t& result, ploutus::protobuf::order_result_t& local_result);
                    /** 主单（base）回报处理；@return 是否新建了 profit/loss 子单。 */
                    bool handle_base_order(const ploutus::protobuf::order_result_t& result, ploutus::protobuf::order_result_t& local_result);

                private:
                    class dual_unique_index_t 
                    {
                        public:
                            void insert(const record_t& record) 
                            {
                                // rid 在入表前已由回报确定（Ts 单号可以为 0，不能用 0 表示未分配）
                                by_lid_[record.lid] = record;
                                by_rid_[record.rid] = record.lid;
                            }

                            void erase_by_lid(uint64_t lid) 
                            {
                                const auto it = by_lid_.find(lid);
                                if (it == by_lid_.end()) {
                                    return;
                                }
                                
                                const auto rid_it = by_rid_.find(it->second.rid);
                                if (rid_it != by_rid_.end() && rid_it->second == lid) {
                                    by_rid_.erase(rid_it);
                                }
                                by_lid_.erase(it);
                            }

                            template <typename Fn>
                            void modify_by_lid(uint64_t lid, Fn fn) 
                            {
                                const auto it = by_lid_.find(lid);
                                if (it == by_lid_.end()) 
                                {
                                    return;
                                }

                                uint64_t old_rid = it->second.rid;
                                fn(it->second);

                                if (it->second.rid != old_rid) 
                                {
                                    const auto rid_it = by_rid_.find(old_rid);
                                    if (rid_it != by_rid_.end() && rid_it->second == lid) 
                                    {
                                        by_rid_.erase(rid_it);
                                    }
                                    by_rid_[it->second.rid] = it->second.lid;
                                }
                            }

                            template <typename Fn>
                            void modify_by_rid(uint64_t rid_key, Fn fn) 
                            {
                                const auto rid_it = by_rid_.find(rid_key);
                                if (rid_it == by_rid_.end()) 
                                {
                                    return;
                                }

                                modify_by_lid(rid_it->second, fn);
                            }

                            struct lid_index 
                            {
                                dual_unique_index_t& parent;

                                struct iterator 
                                {
                                    std::unordered_map<uint64_t, record_t>::iterator it;

                                    record_t& operator*() const { return it->second; }
                                    record_t* operator->() const { return &it->second; }
                                    friend bool operator==(const iterator& lhs, const iterator& rhs) 
                                    {
                                        return lhs.it == rhs.it;
                                    }

                                    friend bool operator!=(const iterator& lhs, const iterator& rhs) 
                                    {
                                        return !(lhs == rhs);
                                    }

                                    iterator& operator++() 
                                    {
                                        ++it;
                                        return *this;
                                    }
                                };

                                void erase(uint64_t lid) { parent.erase_by_lid(lid); }
                                void erase(iterator it)  { parent.erase_by_lid(it.it->first); }

                                iterator end()   { return iterator{parent.by_lid_.end()}; }
                                iterator begin() { return iterator{parent.by_lid_.begin()}; }
                                iterator find(uint64_t lid) { return iterator{parent.by_lid_.find(lid)}; }

                                template <typename Fn>
                                void modify(iterator it, Fn fn) { parent.modify_by_lid(it.it->first, fn); }
                            };

                            struct rid_index 
                            {
                                dual_unique_index_t& parent;

                                struct iterator 
                                {
                                    std::unordered_map<uint64_t, record_t>::iterator it;

                                    record_t& operator*() const { return it->second; }
                                    record_t* operator->() const { return &it->second; }

                                    friend bool operator==(const iterator& lhs, const iterator& rhs) 
                                    {
                                        return lhs.it == rhs.it;
                                    }

                                    friend bool operator!=(const iterator& lhs, const iterator& rhs) 
                                    {
                                        return !(lhs == rhs);
                                    }

                                    iterator& operator++() 
                                    {
                                        ++it;
                                        return *this;
                                    }
                                };

                                iterator find(uint64_t rid_key) 
                                {
                                    const auto rid_it = parent.by_rid_.find(rid_key);
                                    if (rid_it == parent.by_rid_.end()) 
                                    {
                                        return iterator{parent.by_lid_.end()};
                                    }
                                    return iterator{parent.by_lid_.find(rid_it->second)};
                                }

                                iterator end() { return iterator{parent.by_lid_.end()}; }
                                iterator begin() { return iterator{parent.by_lid_.begin()}; }

                                template <typename Fn>
                                void modify(iterator it, Fn fn) { parent.modify_by_lid(it.it->first, fn); }
                            };

                            lid_index by_lid() { return lid_index{*this}; }
                            rid_index by_rid() { return rid_index{*this}; }

                        private:
                            std::unordered_map<uint64_t, record_t> by_lid_;  // local_id → bracket 记录（主索引）
                            std::unordered_map<uint64_t, uint64_t> by_rid_;  // rid → 组内任一 lid（关联反查）
                    };

                    uint64_t local_id_;                                  // 当前处理中的 local_id 上下文
                    std::recursive_mutex mutex_;
                    dual_unique_index_t records_;                        // 活跃 bracket 双索引；remove 时 erase
                    std::set<uint64_t> to_places_;                       // 下一 tick handle_market 待下单的 lid 集合
                    std::queue<uint64_t> pending_keys_;                  // 已发单、待 NEW 回报确认的 key（按下单顺序）
                    std::deque<action_t> outbox_;                        // 待发动作，顺序与 pending_keys_ 一致
                    bool flushing_ = false;                              // 有线程正在 flush_orders 发单（mutex_ 保护）
                    std::shared_ptr<order_handler_t> order_handler_;     // 实际发单与行情订阅代理

                    double multiplier_;                                  // 合约乘数；PnL/价位 tick 换算
                    std::string contract_;                               // trade_symbol 合约名
                    types::market_data_t* market_data_;                 // ACK_MKT 绑定；flat/market 定价来源
                    std::map<uint64_t, order_stat_t> removed_orders_;    // 已终态移除的 bracket 统计缓存

                    std::string tag_;                                    // 日志前缀
                    int64_t term_vol_{0};                                // 终止 flatten 累计成交量（统计）
                    double term_turnover_{0};                            // 终止 flatten 累计成交额
                    std::set<uint64_t> terms_;                           // 已进入终止流程的 rid 集合
                    std::atomic<int64_t> term_flat_{0};                  // 终止 flatten 在途标志
                    std::atomic<uint64_t> term_ticks_{0};                // terminate(N) 设置；N tick 后 place_terminate
                    std::unordered_map<uint64_t, record_t> pending_orders_;       // key=pending key（与 lid 无关）
                    uint64_t next_pending_key_ = 0;                               // pending_orders_ 的 key 计数
                    std::unordered_map<uint64_t, record_t> profits_, flats_;      // 已 spawn 的止盈/flatten 腿缓存（按 lid）
                    std::unordered_map<uint64_t, int64_t> to_profits_, to_flats_; // 待补止盈/flat 量（主单成交后扣减）
            };

        }
    }
}

#endif
