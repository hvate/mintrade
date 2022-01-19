/*
 * Copyrights (c) 2017 Ping Xu
 * All rights reserved
 */

#ifndef __PLOUTUS_EXCHANGE_TD_PATS_T__
#define __PLOUTUS_EXCHANGE_TD_PATS_T__

#include "td_sim_i.h"
#include "../i/sender_i.h"
#include "../protobuf/msg_t.h"
#include "../os/fstream.h"
#include "protobuf/order_t.pb.h"
#include "protobuf/market_data_t.pb.h"
#include "../signal/market_data_t.h"

#include <boost/filesystem/path.hpp>
#include <vector>
#include <memory>
#include <queue>

namespace ploutus
{
    namespace exchange
    {
        class td_pats_t :
            public td_sim_i
        {
        public:
            td_pats_t(std::shared_ptr<ploutus::i::sender_i> md_server);
            ~td_pats_t();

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
            void response_cancel(
                const ploutus::protobuf::cancel_order_t & cancel,
                std::shared_ptr<i::receptor_i> receptor);
            void response_filled(
                std::shared_ptr<i::receptor_i> receptor,
                ploutus::protobuf::order_result_t & result);
        private:
            struct order_t
            {
                protobuf::order_result_t result;
                std::shared_ptr<i::receptor_i> receptor;
            };
            std::map<std::string, ploutus::signal::market_data_t *> market_data_;
            std::map<int64_t, ploutus::protobuf::order_result_t> results_;
            std::map<int64_t, std::shared_ptr<i::receptor_i>> receptors_;
            int64_t local_id_;
            std::queue<std::shared_ptr<order_t>> orders_;
        };
    }
}
#endif
