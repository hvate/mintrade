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
#include "ploutus/log/logger_t.h"
#include "ploutus/interface/receptor_i.h"

#include <cstdint>
#include <map>
#include <set>
#include <mutex>
#include <deque>
#include <memory>
#include <vector>
#include <unordered_map>

namespace ploutus
{
    namespace pricer
    {
        namespace strategy
        {
            /*
             * 止盈止损处理器：receptor_wchain_i，NEW/ACCEPT 也 chain 供 regression 跟踪 bracket。
             *
             * 生命周期：place_limit_order 建 record → ORD_STS 更新 → 触发 profit/loss/flat 子单。
             *
             * 锁与发单：mutex_ 内只改状态，下单 / 撤单先记进 outbox_，放锁后由 flush_orders 发出。
             * 持锁调 order_handler 会和柜台锁（如 FTDC plc_mutex_，持锁回调 NEW 进来）形成锁序环。
             * 登记时向 order_handler 取 logical_id，第一条回报按它绑定 pending 单（回报先后不一定等于发单先后）。
             * 同一时刻只有一个线程在发，其它线程（或发单时同步回调进来的本线程）登记的单交给它按序发完。
             */
            class losswin_handler_t : public i::receptor_wchain_i, public std::enable_shared_from_this<losswin_handler_t>
            {
                private:
                    /* 单笔 bracket 组：target + profit/loss 关联单及 Ts local_id/rid 映射。 */
                    struct record_t
                    {
                        uint64_t rid = 0;                  // 本腿的报单号，用于回报和撤单
                        uint64_t lid = 0;                  // bracket 组号，主单与子腿共享
                        bool     is_term = false;          // 汇总终止单
                        bool     is_profit = false;        // 止盈子单
                        bool     is_flat = false;          // 普通平仓子单
                        bool     is_stopped = false;       // 主单已停止，不再补止盈
                        bool     terminating = false;      // 迟到的成交也并入本轮终止
                        bool     is_market = false;        // 主单是否 IOC/市价路径（影响 flat 定价）
                        int64_t  volume = 0;               // 剩余目标量（手）；回报后递减
                        double   target_px = 0.0;          // 主单目标价
                        double   profit_px = 0.0;          // 止盈限价
                        double   loss_px = 0.0;            // 止损限价
                        bool     cancel_on_report = false; // 等可撤的非终态回报到达后再撤

                        std::vector<uint64_t> related_ids;         // 主单记录关联子单的报单号
                        ploutus::protobuf::order_result_t result;  // 合并后的柜台回报快照
                    };
                
                public:
                    /* 一组 bracket 单的价位/数量快照，供 log_summary 输出。 */
                    struct order_stat_t
                    {
                        double target_px;
                        double target_qty;
                        double profit_px;
                        double profit_qty;
                        double flat_px;
                        double flat_qty;
                    };

                    /*
                     * @param order_handler 实际发单的 order_handler_t；本类代其 subscribe 并 chain ORD_STS。
                     */
                    explicit losswin_handler_t(std::shared_ptr<order_handler_t> order_handler);
                    /* 同上，multiplier 用于盈亏和价位、tick 的换算。 */
                    losswin_handler_t(std::shared_ptr<order_handler_t> order_handler, double multiplier);
                    /* 按 (order_handler 实例, key) 缓存 losswin（同策略共享 bracket 状态）；只存 weak_ptr。 */
                    static std::shared_ptr<losswin_handler_t> get_losswin(const std::string& key, std::shared_ptr<order_handler_t> order_handler);

                    ~losswin_handler_t();
                    losswin_handler_t(const losswin_handler_t&) = delete;
                    losswin_handler_t& operator=(const losswin_handler_t&) = delete;

                    /* 经 order_handler 向 Ss 订阅 trade_symbol。 */
                    void subscribe();
                    /* 经 order_handler 退订行情。 */
                    void unsubscribe();
                    /*
                     * 下 target GFD + 关联 profit/loss 限价单。
                     * @return bracket 组号（本处理器分配）
                     */
                    uint64_t place_limit_order(uint64_t timestamp, int64_t volume, double target_px, double profit_px, double loss_px);

                    /* IOC 主单加止盈 / 止损 bracket；主单定价按 order_handler 的 smart_market 规则。 */
                    uint64_t place_market_order(uint64_t timestamp, int64_t volume, double profit_px, double loss_px);

                    /* 已有成交价位，仅补 profit/loss 腿（win 侧）。 */
                    uint64_t place_win_order(uint64_t timestamp, int64_t volume, double filled_price, double profit_px, double loss_px);
                    /* 已有成交价位，仅补 loss 腿。 */
                    uint64_t place_loss_order(uint64_t timestamp, int64_t volume, double filled_px, double loss_px);

                    /*
                     * 按 adjust[5] 五档价位批量下 bracket 组；order_id 输出各单 local_id。
                     * @param adjust 由 utils::init_adjust 填充的目标/止盈/止损价位数组
                     */
                    void place_adjust_orders(uint64_t timestamp, int64_t volume, double target_px, double take_profit, double stop_loss, double ticksize, double (&adjust)[5], std::vector<uint64_t>& order_id, const std::string& tag);
                    /* 撤销指定 local_id 及其关联 profit/loss 单。 */
                    void stop_order(uint64_t local_id);
                    /* 按行情分批平仓，传 0 时下一笔行情一次发出。 */
                    void terminate(uint64_t ticks);
                    /* 按 base_id 列表汇总各组 order_stat_t 并写日志。 */
                    void log_summary(const std::vector<uint64_t>& base_id);
                    std::shared_ptr<order_handler_t> get_order_handler();
                    /* 导出指定 local_id 的 order_stat_t（含已 remove 的缓存）。 */
                    void log_order(uint64_t local_id, order_stat_t& stat);
                    /*
                     * ORD_STS 入口：更新 records_，触发 profit/loss/flat；
                     * chain_recv 转发至 regression（含 NEW/ACCEPT）。
                     */
                    virtual void recv(const ploutus::protobuf::msg_t& msg) override;

                private:
                    /* 主单成交后下 flatten 单（市价或限价，视 record 状态）。 */
                    void place_flat(const record_t& base, int64_t volume);
                    /* 下止盈腿。 */
                    void place_profit(const record_t& base, int64_t volume);
                    /* term_ticks_ 到期：批量 flatten 所有未终止 record。 */
                    void place_terminate(void);
                    /* 仅退回已确认未成交的终止量。调用方持有 mutex_。 */
                    void restore_term_volume(int64_t volume);
                    void stop_order_nolock(uint64_t local_id);
                    /* 该 local_id 对应 bracket 是否已全部终态。 */
                    void remove_order(uint64_t local_id);
                    bool is_order_done(uint64_t local_id);
                    /* 检查是否需补 flat 单（如 profit 已成交但 target 仍有量）。 */
                    void check_and_flat_order(uint64_t local_id);
                    /* 计算某 local_id 关联组的净持仓量。 */
                    int64_t calc_order_position(uint64_t local_id);

                    void handle_market();
                    /* 待发的下单 / 撤单动作；持 mutex_ 时只登记，放锁后 flush_orders 发出。 */
                    struct action_t
                    {
                        enum kind_t { MARKET, GFD, IOC, CANCEL };
                        kind_t   kind = MARKET;
                        uint64_t timestamp  = 0;
                        int64_t  volume     = 0;
                        double   price      = 0;
                        uint64_t order_id   = 0; // CANCEL：要撤的 Ts local_id
                        int32_t  logical_id = 0; // 下单：登记 pending 时取的号，随单发出
                    };
                    /* 登记一笔下单：取 logical_id，pending 与 outbox 同在 mutex_ 内入队。须持 mutex_。 */
                    void queue_order(record_t record, action_t::kind_t kind, uint64_t timestamp, int64_t volume, double price);
                    /* 登记撤单。须持 mutex_。 */
                    void queue_cancel(uint64_t order_id);
                    /* 发出 outbox_ 里的动作；调用方不能持 mutex_。已有线程在发时直接返回，由它发完。 */
                    void flush_orders();
                    /* 第一条回报不是 NEW 时（经 Ts 下单）用它绑定 pending 单。须持 mutex_。 */
                    void bind_if_first_report(const ploutus::protobuf::order_result_t& result);
                    void handle_new_order(const ploutus::protobuf::order_result_t& result);
                    /* 合并柜台回报到 local_result；@return 是否应继续处理。 */
                    bool handle_result(const ploutus::protobuf::order_result_t& result, ploutus::protobuf::order_result_t& local_result);
                    /* 主单（base）回报处理；@return 是否新建了 profit/loss 子单。 */
                    bool handle_base_order(const ploutus::protobuf::order_result_t& result, ploutus::protobuf::order_result_t& local_result);

                private:
                    /*
                     * 双键索引：by_lid_ 存 record（主索引，lid 唯一），by_rid_ 存 rid → lid（反查）。
                     *   
                     * 契约：
                     *    - record.lid 唯一。insert 时 lid 已存在会先清旧 rid 映射再覆盖。
                     *    - record.rid 应为 Ts local_id（全局唯一）；冲突时 by_rid_ 覆盖旧映射并打 WARN。
                     *    - modify_* 的 fn 不得修改 record.lid（by_lid_ 的 key）。
                     *    - 不加锁，调用方持 losswin_handler_t::mutex_。
                     *    - begin/end 遍历顺序按 lid 的 hash 序，与 rid 无关；遍历中不得 insert / erase_lid。
                     */
                    class dual_key_index_t 
                    {
                        public:
                            using const_iterator = std::unordered_map<uint64_t, record_t>::const_iterator;

                        public:
                            const_iterator begin() const { return by_lid_.begin(); }
                            const_iterator end()   const { return by_lid_.end(); }

                            bool empty()  const { return by_lid_.empty(); }
                            size_t size() const { return by_lid_.size(); }
                            
                            // 只读查询：返回 const 指针；修改走 modify_*，删除走 erase_lid
                            const record_t* find_lid(uint64_t lid) const 
                            {
                                auto it = by_lid_.find(lid);
                                return it == by_lid_.end() ? nullptr : &it->second;
                            }

                            const record_t* find_rid(uint64_t rid) const
                            {
                                auto it = by_rid_.find(rid);
                                return it == by_rid_.end() ? nullptr : find_lid(it->second);
                            }
                            
                            // lid 已存在先清旧 rid；rid 冲突打 WARN
                            void insert(record_t record) 
                            {
                                const uint64_t lid = record.lid;
                                const uint64_t rid = record.rid;
                                
                                erase_by_lid(lid);

                                if (auto it = by_rid_.find(rid); it != by_rid_.end())
                                {
                                    PLOUTUS_LOGW("[dual_key_index] rid {} collision, prev lid {}, new lid {}", rid, it->second, lid);
                                }

                                by_rid_[rid] = lid;
                                by_lid_.emplace(lid, std::move(record));
                            }
                            
                            // 按 lid 删；返回是否删除了
                            bool erase_by_lid(uint64_t lid) 
                            {
                                auto it = by_lid_.find(lid);
                                if (it == by_lid_.end())   return false;
                                
                                if (auto rit = by_rid_.find(it->second.rid); rit != by_rid_.end() && rit->second == lid) 
                                {
                                    by_rid_.erase(rit);
                                }
                                by_lid_.erase(it);
                                return true;
                            }

                            // 按 lid 改；fn 不得改 record.lid
                            template <typename Fn>
                            void modify_lid(uint64_t lid, Fn fn) 
                            {
                                auto it = by_lid_.find(lid);
                                if (it == by_lid_.end()) return;

                                uint64_t old_rid = it->second.rid;
                                fn(it->second);

                                if (it->second.rid != old_rid) 
                                {
                                    if (auto rit = by_rid_.find(old_rid); rit != by_rid_.end() && rit->second == lid) 
                                    {
                                        by_rid_.erase(rit);
                                    }

                                    if (auto rit = by_rid_.find(it->second.rid); rit != by_rid_.end() && rit->second != lid)
                                    {
                                        PLOUTUS_LOGW("[dual_key_index] modify rid {} collision, prev lid {}, new lid {}", it->second.rid, rit->second, lid);
                                    }
                                    by_rid_[it->second.rid] = lid;
                                }
                            }
                            
                            // 按 rid 改
                            template <typename Fn>
                            void modify_rid(uint64_t rid_key, Fn fn) 
                            {
                                auto rid_it = by_rid_.find(rid_key);
                                if (rid_it == by_rid_.end()) return;

                                modify_lid(rid_it->second, std::move(fn));
                            }

                        private:
                            std::unordered_map<uint64_t, record_t> by_lid_;  // local_id → bracket 记录（主索引）
                            std::unordered_map<uint64_t, uint64_t> by_rid_;  // rid → 组内任一 local_idd（关联反查）
                    };

                private:
                    uint64_t local_id_;                                           // 下一个 bracket 组号，0 表示失败
                    std::recursive_mutex mutex_;                                  // 保护发单/撤单
                    dual_key_index_t records_;                                    // 活跃 bracket 双索引；remove 时 erase
                    std::set<uint64_t> to_places_;                                // 下一 tick handle_market 待下单的 lid 集合
                    std::deque<action_t> outbox_;                                 // 待发动作，按登记顺序
                    bool flushing_ = false;                                       // 有线程正在 flush_orders 发单（mutex_ 保护）
                    std::shared_ptr<order_handler_t> order_handler_;              // 实际发单与行情订阅代理

                    double multiplier_;                                           // 合约乘数；盈亏和价位、tick 的换算
                    std::string contract_;                                        // 将要交易的合约名
                    types::market_data_t* market_data_;                           // ACK_MKT 绑定；flat/market 定价来源
                    std::map<uint64_t, order_stat_t> removed_orders_;             // 已终态移除的 bracket 统计缓存

                    std::string tag_;                                             // 日志前缀
                    int64_t term_vol_{0};                                         // 终止 flatten 累计成交量（统计）
                    double term_turnover_{0};                                     // 终止 flatten 累计成交额
                    std::unordered_map<uint64_t, record_t> terms_;                // 终止单原始数量和最新回报
                    int64_t term_flat_{0};                                        // 未发出的终止量，读写均持 mutex_
                    uint64_t term_ticks_{0};                                      // 剩余分批次数
                    static constexpr unsigned max_term_retries = 3;
                    unsigned term_retries_left_{0};                               // 最后一批之后的补发次数
                    std::map<int32_t, record_t> pending_orders_;                  // 已登记、待第一条回报绑定的单（key=logical_id，有序：回报不带号时取最早的）
                    bool logical_id_missing_logged_ = false;                      // 已打过"回报不带 logical_id"的 WARN
                    std::unordered_map<uint64_t, record_t> profits_, flats_;      // 已 spawn 的止盈/flatten 腿缓存（按 lid）
                    std::unordered_map<uint64_t, int64_t> to_profits_, to_flats_; // 待补止盈/flat 量（主单成交后扣减）
            };

        }
    }
}

#endif
