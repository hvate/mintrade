/*
 * 2026 Hvate
 * All rights reserved.
 *
 * trade_server_t — 策略与 Td 之间的交易服务（Ts）。
 * 职责：
 * - send(PLC_ORD)：分配策略 local_id（纳秒时间戳）、过 sm→pm→sc→om 风控链，通过后转发 Td
 * - send(ABT_ORD)：rget_id 将策略 local_id 反查为 Td local_id 后撤单
 * - send(EXT_ABT)：按 exchange_id 透传 Td（receptor 透传，可不经 Ts 回报）
 * - recv(ORD_STS)：NEW 时 map_id 绑定 Td↔策略 id；回报改写 id 后经 sm_->on_result 按 local_id 路由
 * - idmap_ / ridmap_：双向 local_id 映射；id2result_：在途委托缓存；pending_stack_：NEW 映射栈
 * 线程契约：非线程安全；单 receptor 线程驱动 send/recv（策略发单与 Td 回报同线程或同步回调链）。
 * pending_stack_ / idmap_ 由 mutex_ 保护是为同线程嵌套可重入，非跨线程并发；position_manager_t 内
 * g_processing_volume_committed 为 thread_local，仅用于同线程装饰器链 post(false) 回滚。
 * 详见 docs/TRADE_SERVER.md §线程与并发、docs/E2E_PIPELINE.md §阶段 5–7。
 */
#ifndef __PLOUTUS_OMS_TRADE_SERVER_T__
#define __PLOUTUS_OMS_TRADE_SERVER_T__

#include "position_manager_t.h"
#include "strategy_manager_t.h"
#include "protobuf/query_t.pb.h"
#include "protobuf/order_t.pb.h"
#include "ploutus/protobuf/msg_t.h"
#include "ploutus/interface/sender_i.h"
#include "ploutus/interface/receptor_i.h"

#include <map>
#include <deque>
#include <mutex>
#include <atomic>
#include <string>

namespace ploutus
{
    namespace trade
    {
        /**
        * Trade Server：同时实现 sender_i（策略发单）与 receptor_i（Td 回报）。
        * ORD 路由权威：send(msg, receptor) → sm_->add(local_id, receptor) → post_on_result 按 local_id 回传。
        * register_strategy 仅维护名→receptor 查询表（get_strategy），不参与发单路由。
        *
        * 线程/并发：NOT thread-safe — 禁止多线程并发 send/recv 同一实例。
        * 设计为单 receptor 线程：策略 send、Td recv 在同一线程或同步回调链上串行调用。
        * mutex_ 保护 pending_stack_、idmap_ 等是为同线程嵌套可重入（如 send 内同步触发 recv），
        * 非为多线程并发；若需多线程访问，须将全部可变状态纳入统一锁或外部分发至单线程队列。
        */
        class trade_server_t : public i::sender_i, public i::receptor_i, public std::enable_shared_from_this<trade_server_t>
        {
            public:
                /**
                 * 工厂：组装 om ← sc ← pm ← sm（调用顺序 sm → pm → sc → om）。
                 * @param allow_close_today 传给 position_manager_t，控制今/昨仓平仓规则
                */
                static std::shared_ptr<trade_server_t> new_trade_server(std::shared_ptr<i::sender_i> td, bool allow_close_today = true);
                ~trade_server_t(void);
                trade_server_t(const trade_server_t&) = delete;
                trade_server_t& operator = (const trade_server_t&) = delete;

                /** 启动查询：先 QUE_ORD POSITION；POS_STS 后链式 CUSTOMERCAPITAL。 */
                void init_query();
                /** init_query 链：POS_STS 后发送 CUSTOMERCAPITAL 查询。 */
                void send_init_customer_capital_query();
                /** 重载 position_manager 配置。 */
                void reload_config();
                /** 向 Td 查询持仓并刷新 pm_。 */
                void reload_position();
                void reset_margin(long);
                /** 运行时更新合约涨跌停价（转发至 position_manager_t）。 */
                void update_price_limits(const std::string& contract, double max_price, double min_price);
                /** 打印 pm_ 中指定 contract 的持仓账本。 */
                void print_positions(const std::string& contract);
                /** Td 下行：ORD_STS 映射 id 并转发策略；查询类更新 pm_。 */
                virtual void recv(const protobuf::msg_t& msg) override final;
                /** 策略上行：PLC_ORD/ABT_ORD/查询等。 */
                virtual void send(protobuf::msg_t& msg, std::shared_ptr<i::receptor_i> receptor) final;
                /** 登记策略名→receptor，供 get_strategy 查询；ORD 路由以 send 的 receptor 为准。 */
                void register_strategy(const std::string& name, std::shared_ptr<i::receptor_i> receptor);

                /** 单测：拒单后 sm_ 是否仍登记该 local_id（P1-8 无 orphan receptor）。 */
                bool has_receptor_for_test(const uint64_t id);

            private:
                /** 终态 ORD_STS 后清除 id2result_ 与 idmap_ 中该 local_id 映射。 */
                void del_result(const uint64_t id);
                /** idmap_ 是否已有 from_id（策略 local_id）映射。 */
                bool know_id(const uint64_t from_id);
                /** 策略 local_id → Td local_id（撤单用）；无映射时返回 false。 */
                bool rget_id(const uint64_t to_id, uint64_t& from_id);
                /** Td local_id → 策略 local_id。 */
                uint64_t get_id(const uint64_t from_id);
                void clean_idmap(const uint64_t from_id);
                /** 在途委托快照；id 为策略 local_id。 */
                protobuf::order_result_t& get_result(const uint64_t id);
                /** NEW 时绑定 Td local_id ↔ 策略 local_id。 */
                void map_id(const uint64_t from_id, const uint64_t to_id);
                std::shared_ptr<i::receptor_i> get_strategy(const std::string& name);
                /** 名表非空且 send 的 receptor 与任一登记项不一致时 WARN（路由仍用 per-send receptor）。 */
                void warn_if_unregistered_receptor(std::shared_ptr<i::receptor_i> receptor);

                /** PLC_ORD / BAT_PLC_ORD 待映射策略 id 栈（支持嵌套 send）。 */
                struct pending_map_ctx_t
                {
                    enum kind_t { SINGLE, BATCH } kind;
                    uint64_t single_id = 0;
                    std::deque<uint64_t> batch_ids;
                };

                void pop_pending();
                void push_pending_single(const uint64_t id);
                bool consume_pending_new_id(uint64_t& to_id);
                void push_pending_batch(std::deque<uint64_t> ids);

            private:
                trade_server_t(std::shared_ptr<i::sender_i> td, bool allow_close_today);

            private:
                std::recursive_mutex mutex_;                                              // 同线程 send/recv 嵌套可重入；非跨线程并发保护                                              
                std::shared_ptr<i::sender_i> td_;                                         // 真实/仿真柜台 sender；PLC_ORD/ABT_ORD 出口
                std::atomic<bool> query_pos_{false};                                      // 已成功应用 POS_STS；失败回报不占槽
                std::atomic<bool> query_cap_{false};                                      // 已成功应用 CUSCAP_STS；失败回报不占槽
                std::atomic<bool> init_query_awaiting_capital_{false};                    // POS_STS 后链式发送 CUSTOMERCAPITAL
                std::map<uint64_t, uint64_t> idmap_;                                      // 策略 local_id → Td local_id（NEW 时 map_id 写入）
                std::map<uint64_t, uint64_t> ridmap_;                                     // Td local_id → 策略 local_id（ORD_STS 改写 id 用）
                std::shared_ptr<position_manager_t> pm_;                                  // 风控链首端：持仓/保证金/开平方向
                std::shared_ptr<strategy_manager_t> sm_;                                  // 风控链末端：local_id → 策略 receptor 路由
                std::deque<pending_map_ctx_t> pending_stack_;                             // NEW 回报消费策略 local_id；mutex_ 防同线程重入
                std::map<uint64_t, protobuf::order_result_t> id2result_;                  // 在途委托快照；终态后 del_result 清除
                std::map<std::string, std::shared_ptr<i::receptor_i>> strat_name2strat_;  // register_strategy 名表；get_strategy 查询用
        };
    }
}
	
#endif

