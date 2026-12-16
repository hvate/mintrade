/*
 * 2026 Hvate
 * All rights reserved.
 *
 * td_market_t — bridge 回测默认仿真 Td（即时全成 + slippage）。
 * 职责：
 * - send(PLC_ORD)：查/缓存 ticksize、response_ack 回 NEW，委托入队 orders_
 * - process_orders：FIFO 逐单 ACCEPT → FILLED；成交价 = target_px ± slippage_in_tick_ × tick
 * - recv：ACK/PUB_MKT 仅 DEBUG 日志（不读 bid/ask、不在此撮合）
 * - reset：遍历 filled_order_ 调用 reset_stat 清零 per-contract 统计
 * 不支持 ABT_ORD / IOC·GFD 区分；回报序列 NEW → ACCEPT → FILLED。
 * 线程契约：bridge 单线程驱动 send/recv/process_orders（每 tick 末撮合）。
 * 详见 exchange/README.md §td_market_t、td_sim_i。
 */
#ifndef __PLOUTUS_EXCHANGE_TD_MARKET_T__
#define __PLOUTUS_EXCHANGE_TD_MARKET_T__

#include "td_sim_i.h"
#include "os/fstream.h"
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
         * 简易仿真柜台：send 入队，tick 末 process_orders 即时全成。
         * 相对 td_pats_t 不读盘口、不排队；相对 td_rander_t 经 td_sim_i 收 PUB_MKT 驱动撮合。
         *
         * 链路：Ts PLC_ORD → send → NEW → orders_ → PUB_MKT → process_orders → ACCEPT/FILLED → Ts。
         */
        class td_market_t : public td_sim_i
        {
            public:
                /*
                 * @param md_server SUB_SYM 目标；PUB_MKT 由 bridge tick 末触发 process_orders
                 * @param slippage 滑点（tick 数）；买加卖减，0 则不调价且可不查 ticksize
                 */
                td_market_t(std::shared_ptr<ploutus::i::sender_i> md_server, double slippage);
                ~td_market_t();

                /* 新交易日/回放重置：清零各合约 filled_* 统计；返回 false 表示一步完成。 */
                virtual bool reset() override final;
                /* 弹出 orders_ 逐单 ACCEPT → FILLED（slippage 调价）并更新 filled_order_/filled_qty_。 */
                virtual void process_orders() override final;
                /* ACK/PUB_MKT 调试日志；本类不在 recv 内撮合。 */
                virtual void recv(const ploutus::protobuf::msg_t& msg) override final;
                /* PLC_ORD：ACK NEW 并入队 orders_；不支持撤单。 */
                virtual void send(protobuf::msg_t& req, std::shared_ptr<i::receptor_i> receptor) override final;

            private:
                /* 构造 NEW 回报：分配 local_id、填委托字段，经 receptor 推送 ORD_STS。 */
                void response_ack(const ploutus::protobuf::place_order_t& order, std::shared_ptr<i::receptor_i> receptor, ploutus::protobuf::order_result_t& result);

            private:
                struct order_t
                {
                    double ticksize;                              // 合约 tick；slippage 换算用
                    double price;                                 // 委托限价（target_px）
                    int64_t volume;                               // 委托量（手）；process_orders 全成
                    protobuf::order_result_t result;              // 在途回报；response_ack 写 NEW，process_orders 更新 ACCEPT/FILLED
                    std::shared_ptr<i::receptor_i> receptor;      // ORD_STS 回调目标（trade_server_t）
                };

                double slippage_in_tick_;                         // 成交滑点（tick 数）；买加卖减
                std::map<std::string, double> ticksize_map_;      // 合约 → tick；首次下单时缓存
                std::queue<std::shared_ptr<order_t>> orders_;     // 待成交 FIFO；process_orders 逐单即时 FILLED
        };
    }
}
#endif
