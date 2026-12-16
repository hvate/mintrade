/*
 * 2026 Hvate
 * All rights reserved.
 *
 * td_pats_t — PATS 风格仿真 Td：读盘口 bid/ask 做排队与触价成交（相对 td_market_t 更细）。
 * 职责：
 * - send(PLC_ORD)：response_ack(NEW/ACCEPT) → IOC 即时 FILLED；GFD 价穿盘即时 FILLED 否则挂 results_
 * - send(ABT_ORD)：response_cancel 撤在途单
 * - recv(PUB_MKT)：update_signal_md 刷新盘口 → 触价撮合 results_ 在途单
 * - recv(ACK_MKT)：绑定 contract → market_data_t 指针
 * - process_orders：FIFO 弹出 orders_ 推送 ORD_STS（ACK/FILLED/CANCEL）
 * - reset：遍历 filled_order_ 调用 reset_stat
 * 不支持部分成交；回报经 orders_ 队列异步推送。
 * 线程契约：bridge 单线程驱动 send/recv/process_orders。
 * 详见 exchange/README.md §td_pats_t。
 */
#ifndef __PLOUTUS_EXCHANGE_TD_PATS_T__
#define __PLOUTUS_EXCHANGE_TD_PATS_T__

#include "td_sim_i.h"
#include "os/fstream.h"
#include "types/market_data_t.h"
#include "protobuf/order_t.pb.h"
#include "ploutus/protobuf/msg_t.h"
#include "protobuf/market_data_t.pb.h"
#include "ploutus/interface/sender_i.h"

#include <queue>
#include <memory>
#include <vector>

namespace ploutus
{
    namespace exchange
    {
        /*
         * PATS 仿真柜台：send 入队或挂 results_，PUB_MKT 触价撮合，process_orders 推送回报。
         * 相对 td_market_t 读 bid/ask 盘口并区分 IOC/GFD；相对 td_rander_t 经 td_sim_i 收行情驱动。
         *
         * 链路：Ts PLC_ORD → send → NEW/ACCEPT → PUB_MKT 触价 → process_orders → FILLED/CANCEL → Ts。
         */
        class td_pats_t : public td_sim_i
        {
            public:
                /*
                 * @param md_server SUB_SYM 目标；PUB_MKT 驱动 recv 内触价撮合。
                 */
                explicit td_pats_t(std::shared_ptr<ploutus::i::sender_i> md_server);
                ~td_pats_t();

                /* PLC_ORD/ABT_ORD：ACK 并入队或挂 results_；GFD 价穿盘即时 FILLED。 */
                virtual void send(protobuf::msg_t& req, std::shared_ptr<i::receptor_i> receptor) override final;
                /* PUB_MKT 刷新盘口并触价撮合；ACK_MKT 绑定 market_data_。 */
                virtual void recv(const ploutus::protobuf::msg_t& msg) override final;
                /* 新交易日/回放重置：清零各合约 filled_* 统计；返回 false 表示一步完成。 */
                virtual bool reset() override final;
                /* FIFO 弹出 orders_ 逐单推送 ORD_STS（ACCEPT/FILLED/CANCEL）。 */
                virtual void process_orders() override final;

            private:
                /* 构造 FILLED 回报并入队 orders_；更新 filled_order_/filled_qty_。 */
                void response_filled(std::shared_ptr<i::receptor_i> receptor, ploutus::protobuf::order_result_t& result);
                /* 构造 CANCEL 回报并入队 orders_；从 results_ 取在途单状态。 */
                void response_cancel(const ploutus::protobuf::cancel_order_t& cancel, std::shared_ptr<i::receptor_i> receptor);
                /* 构造 NEW 回报推送 receptor，并将 ACCEPT 副本入队 orders_。 */
                void response_ack(const ploutus::protobuf::place_order_t& order, std::shared_ptr<i::receptor_i> receptor, ploutus::protobuf::order_result_t& result);

            private:
                struct order_t
                {
                    protobuf::order_result_t result;              // 在途回报状态；随撮合更新
                    std::shared_ptr<i::receptor_i> receptor;      // ORD_STS 路由
                };

                int64_t local_id_;                                                  // 仿真分配的递增 local_id 计数器
                std::queue<std::shared_ptr<order_t>> orders_;                       // 待推送回报 FIFO；process_orders 逐单 recv
                std::map<int64_t, std::shared_ptr<i::receptor_i>> receptors_;       // local_id → 回报 receptor
                std::map<int64_t, ploutus::protobuf::order_result_t> results_;      // local_id → GFD 在途单快照
                std::map<std::string, ploutus::types::market_data_t*> market_data_; // 合约 → ACK_MKT 绑定的行情
        };
    }
}
#endif
