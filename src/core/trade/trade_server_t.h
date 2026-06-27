#ifndef __PLOUTUS_OMS_TRADE_SERVER_T__
#define __PLOUTUS_OMS_TRADE_SERVER_T__

/*
 * trade_server_t — 策略与 Td 之间的交易服务（Ts）。
 *
 * 职责：
 *   - send(PLC_ORD)：分配策略 local_id（纳秒时间戳）、过 position/order 风控链，通过后转发 Td
 *   - send(ABT_ORD)：rget_id 将策略 local_id 反查为 Td local_id 后撤单
 *   - recv(ORD_STS)：NEW 时 map_id 绑定 Td↔策略 id；回报改写 id 后路由至 register_strategy 的 receptor
 *   - idmap_ / ridmap_：双向 local_id 映射；id2result_：在途委托缓存
 *
 * 详见 docs/TRADE_SERVER.md、docs/E2E_PIPELINE.md §阶段 5–7。
 */

#include "position_manage_t.h"
#include "strategy_manager_t.h"
#include "protobuf/query_t.pb.h"
#include "protobuf/order_t.pb.h"
#include "ploutus/protobuf/msg_t.h"
#include "ploutus/interface/sender_i.h"
#include "ploutus/interface/receptor_i.h"

#include <map>
#include <mutex>
#include <atomic>
#include <string>

namespace ploutus
{
    namespace trade
    {
        /**
        * Trade Server：同时实现 sender_i（策略发单）与 receptor_i（Td 回报）。
        * register_strategy 将策略名绑定 receptor，ORD_STS 按策略 local_id 回传。
        */
        class trade_server_t : public i::sender_i, public i::receptor_i, public std::enable_shared_from_this<trade_server_t>
        {
            public:
                /**
                 * 工厂：组装 position_manage → order_manage → self_trade_checker → strategy_manager 链。
                 * @param allow_close_today 传给 position_manage_t，控制今/昨仓平仓规则
                */
                static std::shared_ptr<trade_server_t> new_trade_server(std::shared_ptr<i::sender_i> td, bool allow_close_today = true);
                ~trade_server_t(void);
                trade_server_t(const trade_server_t&) = delete;
                trade_server_t& operator = (const trade_server_t&) = delete;

                /** 启动时向 Td 发 QUE_POS/QUE_CUSCAP 等初始查询。 */
                void init_query();
                /** init_query 链：POS_STS 后发送 CUSTOMERCAPITAL 查询。 */
                void send_init_customer_capital_query();
                /** 重载 position_manage 配置。 */
                void reload_config();
                /** 向 Td 查询持仓并刷新 pm_。 */
                void reload_position();
                void reset_margin(long);
                /** 打印 pm_ 中指定 contract 的持仓账本。 */
                void print_positions(const std::string& contract);
                /** Td 下行：ORD_STS 映射 id 并转发策略；查询类更新 pm_。 */
                virtual void recv(const protobuf::msg_t& msg) override final;
                /** 策略上行：PLC_ORD/ABT_ORD/查询等。 */
                virtual void send(protobuf::msg_t& msg, std::shared_ptr<i::receptor_i> receptor) final;
                /** 注册策略 receptor，供 ORD_STS 路由（weak 由策略侧持有 Ts）。 */
                void register_strategy(const std::string& name, std::shared_ptr<i::receptor_i> receptor);

            private:
                /** 终态 ORD_STS 后清除 id2result_ 与 idmap_ 中该 local_id 映射。 */
                void del_result(const uint64_t id);
                /** idmap_ 是否已有 from_id（策略 local_id）映射。 */
                bool know_id(const uint64_t from_id);
                /** 策略 local_id → Td local_id（撤单用）。 */
                uint64_t rget_id(const uint64_t to_id);
                /** Td local_id → 策略 local_id。 */
                uint64_t get_id(const uint64_t from_id);
                void clean_idmap(const uint64_t from_id);
                /** 在途委托快照；id 为策略 local_id。 */
                protobuf::order_result_t& get_result(const uint64_t id);
                /** NEW 时绑定 Td local_id ↔ 策略 local_id。 */
                void map_id(const uint64_t from_id, const uint64_t to_id);
                std::shared_ptr<i::receptor_i> get_strategy(const std::string& name);

            private:
                trade_server_t(std::shared_ptr<i::sender_i> td, bool allow_close_today);

            private:
                std::recursive_mutex mutex_;
                std::shared_ptr<i::sender_i> td_;                                         // 真实/仿真柜台 sender；PLC_ORD/ABT_ORD 出口
                std::atomic<bool> query_pos_{false};                                      // init_query 已发 QUE_POS，等待 POS_STS
                std::atomic<bool> query_cap_{false};                                      // init_query 已发 QUE_CUSCAP，等待 CUSCAP_STS
                std::atomic<bool> init_query_awaiting_capital_{false};                    // POS_STS 后链式发送 CUSTOMERCAPITAL
                std::map<uint64_t, uint64_t> idmap_;                                      // 策略 local_id → Td local_id（NEW 时 map_id 写入）
                std::map<uint64_t, uint64_t> ridmap_;                                     // Td local_id → 策略 local_id（ORD_STS 改写 id 用）
                std::shared_ptr<position_manage_t> pm_;                                   // 风控链首端：持仓/保证金/开平方向
                std::shared_ptr<strategy_manager_t> sm_;                                  // 风控链末端：local_id → 策略 receptor 路由
                std::map<uint64_t, protobuf::order_result_t> id2result_;                  // 在途委托快照；终态后 del_result 清除
                std::map<std::string, std::shared_ptr<i::receptor_i>> strat_name2strat_;  // register_strategy 登记；PLC_ORD 路由用
        };
    }
}
	
#endif

