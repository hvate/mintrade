/*
* Copyrights (c) 2014 Zhenyu Wu
* All rights reserved.
*/
#ifndef __PLOUTUS_PRICER_COND_TRADER_T__
#define __PLOUTUS_PRICER_COND_TRADER_T__

#include "../protobuf/msg_t.h"
#include "../i/sender_i.h"
#include "../i/receptor_i.h"
#include "protobuf/order_t.pb.h"

#include <atomic>
#include <string>
#include <boost/filesystem/path.hpp>
namespace ploutus
{
    namespace pricer
    {
        class cond_trader_t:
            public i::receptor_i,
            public std::enable_shared_from_this<cond_trader_t>
        {
        public:
            static std::shared_ptr<cond_trader_t> new_cond_trader(
                std::shared_ptr<ploutus::i::sender_i> monitor,
                std::shared_ptr<ploutus::i::sender_i> trader,
                const std::string & instr,
                const boost::filesystem::path & trade_file,
                const bool to_buy);
            static std::shared_ptr<cond_trader_t> new_cond_trader(
                std::shared_ptr<ploutus::i::sender_i> monitor,
                std::shared_ptr<ploutus::i::sender_i> trader,
                const std::string & instr,
                const std::string & price_cond,
                const uint64_t & volume,
                const std::string & trade_price,
                const std::string & mode);
            ~cond_trader_t(void);
            cond_trader_t(const cond_trader_t &) = delete;
            cond_trader_t & operator = (const cond_trader_t &) = delete;
            virtual void recv(const protobuf::msg_t & msg) override final;
        private:
            cond_trader_t(
                std::shared_ptr<ploutus::i::sender_i> trader,
                const std::string & instr,
                const boost::filesystem::path & trade_file,
                const bool to_buy);
            cond_trader_t(
                std::shared_ptr<ploutus::i::sender_i> trader,
                const std::string & instr,
                const std::string & price_cond,
                const uint64_t & volume,
                const std::string & trade_price,
                const std::string & mode);
        private:
            void do_trade();
            bool do_check_price_cond(const double & price);
            void do_parse_price_cond(const std::string & price_cond);
            void do_parse_mode(const std::string & mode);
            bool do_parse_trade_price(const std::string & trade_price);
            void do_deduce_upper_low();
            static void do_init(
                std::shared_ptr<ploutus::i::sender_i> monitor,
                std::shared_ptr<cond_trader_t> & pricer,
                const std::string & instr);
        private:
            protobuf::place_order_t order_;
            std::shared_ptr<ploutus::i::sender_i> trader_;
            double price_, trade_price_;
            uint64_t volume_;
            std::atomic<bool> done_;
            enum 
            {
                BUY_BIT = 1,
                IMMEDEATE_BIT = 2,
                LESS_BIT = 4,
                EQUAL_BIT = 8,
                LIMIT_BIT = 16,
                UPPER_BIT = 32
            };
            std::atomic<uint16_t> mode_;
        };
    }
}
#endif
