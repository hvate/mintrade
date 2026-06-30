/*
 * 2026 Hvate
 * All rights reserved.
 *
 * cond_trader_t — 本模块核心类型声明。
 */
#ifndef __PLOUTUS_PRICER_COND_TRADER_T__
#define __PLOUTUS_PRICER_COND_TRADER_T__

#include "protobuf/order_t.pb.h"
#include "ploutus/protobuf/msg_t.h"
#include "ploutus/interface/sender_i.h"
#include "ploutus/interface/receptor_i.h"

#include <atomic>
#include <string>
#include <boost/filesystem.hpp>

namespace ploutus
{
    namespace pricer
    {
        class cond_trader_t : public i::receptor_i, public std::enable_shared_from_this<cond_trader_t>
        {
            public:
                static std::shared_ptr<cond_trader_t> new_cond_trader(
                    std::shared_ptr<ploutus::i::sender_i> monitor,
                    std::shared_ptr<ploutus::i::sender_i> trader,
                    const std::string& instr, const boost::filesystem::path& trade_file, const bool to_buy);

                static std::shared_ptr<cond_trader_t> new_cond_trader(
                    std::shared_ptr<ploutus::i::sender_i> monitor,
                    std::shared_ptr<ploutus::i::sender_i> trader,
                    const std::string& instr,
                    const std::string& price_cond,
                    const uint64_t& volume,
                    const std::string& trade_price,
                    const std::string& mode);

                ~cond_trader_t(void);
                cond_trader_t(const cond_trader_t&) = delete;
                cond_trader_t& operator = (const cond_trader_t&) = delete;
                virtual void recv(const protobuf::msg_t& msg) override final;

            private:
                cond_trader_t(std::shared_ptr<ploutus::i::sender_i> trader, const std::string& instr, const boost::filesystem::path& trade_file, const bool to_buy);
                cond_trader_t(std::shared_ptr<ploutus::i::sender_i> trader, const std::string& instr, const std::string& price_cond, const uint64_t& volume, const std::string& trade_price, const std::string& mode);

            private:
                void do_trade();
                void do_deduce_upper_low();
                void do_parse_mode(const std::string& mode);
                bool do_check_price_cond(const double& price);
                void do_parse_price_cond(const std::string& price_cond);
                bool do_parse_trade_price(const std::string& trade_price);
                static void do_init(std::shared_ptr<ploutus::i::sender_i> monitor, std::shared_ptr<cond_trader_t>& pricer, const std::string& instr);

            private:
                uint64_t volume_;
                std::atomic<bool> done_;
                double price_, trade_price_;
                protobuf::place_order_t order_;
                std::shared_ptr<ploutus::i::sender_i> trader_;

            private:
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
