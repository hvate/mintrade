/*
 * Copyrights (c) 2017 Ping Xu
 * All rights reserved
 */

#ifndef __PLOUTUS_EXCHANGE_TD_SIM_I__
#define __PLOUTUS_EXCHANGE_TD_SIM_I__

#include "src/ploutus/i/sender_i.h"
#include "src/ploutus/i/receptor_i.h"
#include "src/ploutus/protobuf/msg_t.h"

#include <map>
#include <memory>

namespace ploutus
{
    namespace exchange
    {
        class td_sim_i : public i::sender_i, public i::receptor_i, public std::enable_shared_from_this<td_sim_i>
        {
        public:
            td_sim_i(std::shared_ptr<ploutus::i::sender_i> md_server);
            ~td_sim_i(void);

        public:
            void unsubscribe();
            virtual bool reset() = 0;
            int64_t get_cancel_qty();
            int64_t get_filled_qty();
            int64_t get_filled_order();
            int64_t get_rejected_order();
            virtual void process_orders() = 0;
            void subscribe(const std::string& symbol);
            void reset_stat(const std::string& contract);
            virtual void recv(const ploutus::protobuf::msg_t& msg) = 0;
            virtual void send(protobuf::msg_t& req, std::shared_ptr<i::receptor_i> receptor) = 0;

        public:
            std::map<std::string, int> cancel_qty_;
            std::map<std::string, int> filled_qty_;
            std::map<std::string, int> filled_order_;
            std::map<std::string, int> rejected_order_;
            std::weak_ptr<ploutus::i::sender_i> md_server_;
        };
    }
}

#endif
