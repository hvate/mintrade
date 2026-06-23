/*
 * 2026 Hvate
 * All rights reserved.
 *
 * td_pats_t — PATS 风格仿真柜台：使用原生 market_data_t 做更细的排队/成交建模（相对 td_market_t）。
 *
 * 用于需要 PATS 撮合语义的场景；接口与 td_sim_i 一致，供 bridge 替换 td_market_t。
 */

#ifndef __PLOUTUS_EXCHANGE_TD_PATS_T__
#define __PLOUTUS_EXCHANGE_TD_PATS_T__

#include "td_sim_i.h"
#include "os/fstream.h"
#include "protobuf/order_t.pb.h"
#include "ploutus/protobuf/msg_t.h"
#include "protobuf/market_data_t.pb.h"
#include "ploutus/interface/sender_i.h"
#include "ploutus/signal/market_data_t.h"

#include <queue>
#include <memory>
#include <vector>

namespace ploutus
{
    namespace exchange
    {
        class td_pats_t : public td_sim_i
        {
            public:
                td_pats_t(std::shared_ptr<ploutus::i::sender_i> md_server);
                ~td_pats_t();

                virtual void send(protobuf::msg_t& req, std::shared_ptr<i::receptor_i> receptor) override final;
                virtual void recv(const ploutus::protobuf::msg_t& msg) override final;
                virtual bool reset() override final;
                virtual void process_orders() override final;

            private:
                void response_filled(std::shared_ptr<i::receptor_i> receptor, ploutus::protobuf::order_result_t& result);
                void response_cancel(const ploutus::protobuf::cancel_order_t& cancel, std::shared_ptr<i::receptor_i> receptor);
                void response_ack(const ploutus::protobuf::place_order_t& order, std::shared_ptr<i::receptor_i> receptor, ploutus::protobuf::order_result_t& result);

            private:
                struct order_t
                {
                    protobuf::order_result_t result;              // 在途回报状态；随撮合更新
                    std::shared_ptr<i::receptor_i> receptor;      // ORD_STS 路由
                };

                int64_t local_id_;                                // 仿真分配的递增 local_id 计数器
                std::queue<std::shared_ptr<order_t>> orders_;     // 待撮合挂单队列
                std::map<int64_t, std::shared_ptr<i::receptor_i>> receptors_;          // local_id → 回报 receptor
                std::map<int64_t, ploutus::protobuf::order_result_t> results_;         // local_id → 最新回报快照
                std::map<std::string, ploutus::signal::market_data_t *> market_data_;  // 合约 → ACK_MKT 绑定的行情
        };
    }
}
#endif
