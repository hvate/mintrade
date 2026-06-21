/*
 * 2026 Hvate
 * All rights reserved.
 *
 * td_market_t — 盘口撮合仿真：PUB_MKT 到达时 process_orders 按 bid/ask 与 slippage 撮合挂单队列。
 *
 * 回测默认 Td；IOC/GFD 在 process_orders 中与最新行情价量匹配，回报 NEW/ACCEPT/FILLED/CANCEL。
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
        class td_market_t : public td_sim_i
        {
            public:
                td_market_t(std::shared_ptr<ploutus::i::sender_i> md_server, double slippage);
                ~td_market_t();

                virtual void send(protobuf::msg_t& req, std::shared_ptr<i::receptor_i> receptor) override final;
                virtual void recv(const ploutus::protobuf::msg_t& msg) override final;
                virtual bool reset() override final;
                virtual void process_orders() override final;

            private:
                void response_ack(const ploutus::protobuf::place_order_t& order, std::shared_ptr<i::receptor_i> receptor, ploutus::protobuf::order_result_t & result);

            private:
                struct order_t
                {
                    double ticksize;                              // 合约 tick；撮合价位对齐
                    double price;                                 // 委托限价
                    int64_t volume;                               // 剩余量（手）
                    protobuf::order_result_t result;              // 回报模板；local_id 由 Ts 侧填写
                    std::shared_ptr<i::receptor_i> receptor;      // ORD_STS 回调目标（trade_server_t）
                };

                double slippage_in_tick_;                         // 撮合滑点（tick 数）；买加卖减
                std::map<std::string, double> ticksize_map_;      // 合约 → tick；首次下单时缓存
                std::queue<std::shared_ptr<order_t>> orders_;     // 在途挂单 FIFO；process_orders 逐 tick 撮合
        };
    }
}
#endif
