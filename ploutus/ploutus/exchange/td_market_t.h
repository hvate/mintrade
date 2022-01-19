/*
 * Copyrights (c) 2017 Ping Xu
 * All rights reserved
 */

#ifndef __PLOUTUS_EXCHANGE_TD_MARKET_T__
#define __PLOUTUS_EXCHANGE_TD_MARKET_T__

#include "td_sim_i.h"
#include "../i/sender_i.h"
#include "../protobuf/msg_t.h"
#include "../os/fstream.h"
#include "protobuf/order_t.pb.h"
#include "protobuf/market_data_t.pb.h"

#include <boost/filesystem/path.hpp>
#include <vector>
#include <queue>
#include <memory>

namespace ploutus
{
    namespace exchange
    {
        class td_market_t : public td_sim_i
        {
        public:
            td_market_t(
                std::shared_ptr<ploutus::i::sender_i> md_server,
                double slippage);
            ~td_market_t();

            virtual void send(
                protobuf::msg_t & req,
                std::shared_ptr<i::receptor_i> receptor) override final;
            virtual void recv(const ploutus::protobuf::msg_t & msg) override final;
            virtual bool reset() override final;
            virtual void process_orders() override final;
        private:
            void response_ack(
                const ploutus::protobuf::place_order_t & order,
                std::shared_ptr<i::receptor_i> receptor,
                ploutus::protobuf::order_result_t & result);
        private:
            struct order_t
            {
                double ticksize;
                double price;
                int64_t volume;
                protobuf::order_result_t result;
                std::shared_ptr<i::receptor_i> receptor;
            };
            double slippage_in_tick_;
            std::map<std::string, double> ticksize_map_;
            std::queue<std::shared_ptr<order_t>> orders_;
        };
    }
}
#endif
