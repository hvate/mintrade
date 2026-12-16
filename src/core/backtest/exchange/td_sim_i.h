/*
 * 2026 Hvate
 * All rights reserved.
 *
 * td_sim_i — bridge 回测仿真柜台抽象基类：订阅 Md、维护 per-contract 成交统计。
 * 职责：
 * - subscribe/unsubscribe：向 md_server_ 发 SUB_SYM/UNS_SYM，本实例收 PUB_MKT
 * - send/recv/process_orders/reset：由 td_market_t、td_pats_t 等子类实现撮合
 * - cancel_qty_/filled_* / rejected_order_：bridge 汇总回测结果；reset_stat 按合约清零
 * 线程契约：bridge 单线程驱动 send/recv/process_orders（每 tick 末撮合）。
 * 详见 exchange/README.md §td_sim_i、td_market_t。
 */
#ifndef __PLOUTUS_EXCHANGE_TD_SIM_I__
#define __PLOUTUS_EXCHANGE_TD_SIM_I__

#include "ploutus/protobuf/msg_t.h"
#include "ploutus/interface/sender_i.h"
#include "ploutus/interface/receptor_i.h"

#include <map>
#include <memory>

namespace ploutus
{
    namespace exchange
    {
        /*
         * 仿真柜台抽象基类：子类实现 send/recv/process_orders/reset，本类提供 SUB_SYM 与统计 reset_stat。
         *
         * 回测链路：bridge → td_sim → SUB_SYM → Md 回放 → PUB_MKT → process_orders 撮合。
         */
        class td_sim_i : public i::sender_i, public i::receptor_i, public std::enable_shared_from_this<td_sim_i>
        {
            public:
                /*
                 * @param md_server 仿真行情 sender（md_replayer 或 bridge ss_t），SUB_SYM 目标。
                 */
                td_sim_i(std::shared_ptr<ploutus::i::sender_i> md_server);
                ~td_sim_i(void);

                /* 子类：PLC_ORD/ABT_ORD 撮合逻辑；回报 ORD_STS 至 receptor（通常为 trade_server_t）。 */
                virtual void send(protobuf::msg_t& req, std::shared_ptr<i::receptor_i> receptor) = 0;

                /* 子类：PUB_MKT 触发 process_orders 等；ACK_MKT 绑定行情快照。 */
                virtual void recv(const ploutus::protobuf::msg_t& msg) = 0;

                /* 子类：按当前盘口撮合在途单；每 tick 或定时由 recv 间接调用。 */
                virtual void process_orders() = 0;

                /* 向 md_server_ 发 SUB_SYM，本实例作为 receptor 收 PUB_MKT。 */
                void subscribe(const std::string& symbol);
                /* 发 UNS_SYM 退订仿真行情。 */
                void unsubscribe();

                /* 全合约累计拒单次数（rejected_order_ 各 entry 之和）。 */
                int64_t get_rejected_order();
                /* 全合约累计完全成交单数。 */
                int64_t get_filled_order();
                /* 全合约累计撤单量（手）。 */
                int64_t get_cancel_qty();
                /* 全合约累计成交量（手）。 */
                int64_t get_filled_qty();

                /* 子类：新交易日/新回放重置内部订单簿与在途单。 */
                virtual bool reset() = 0;

                /* 按 contract 清零 cancel_qty_/filled_* / rejected_order_ 统计 map 中对应 entry。 */
                void reset_stat(const std::string& contract);

            protected:
                std::map<std::string,int> cancel_qty_;           // 合约 → 累计撤单量（手）；reset_stat 可清零
                std::map<std::string,int> filled_qty_;           // 合约 → 累计成交量（手）
                std::map<std::string,int> filled_order_;         // 合约 → 完全成交单数
                std::map<std::string,int> rejected_order_;       // 合约 → 拒单次数
                std::weak_ptr<ploutus::i::sender_i> md_server_;  // SUB_SYM 目标；PUB_MKT 驱动 process_orders
        };
    }
}

#endif
