/*
 * 2026 Hvate
 * All rights reserved.
 */

#ifndef __PLOUTUS_PRICER_STRATEGY_TEST_PLACE_ORDER_T__
#define __PLOUTUS_PRICER_STRATEGY_TEST_PLACE_ORDER_T__

#include "strategy_stat_t.h"
#include "protobuf/order_t.pb.h"
#include "ploutus/protobuf/msg_t.h"
#include "ploutus/signal/signal_t.h"
#include "protobuf/market_data_t.pb.h"
#include "ploutus/interface/sender_i.h"
#include "ploutus/interface/receptor_i.h"

namespace ploutus
{
    namespace pricer
    {
        namespace strategy
        {
            class test_place_order_t : public ploutus::i::receptor_i, public std::enable_shared_from_this<test_place_order_t>
            {
            private:
                test_place_order_t(std::shared_ptr<i::sender_i> trade_server, std::shared_ptr<i::sender_i> signal_server);

            public:
                static std::shared_ptr<test_place_order_t> new_test_place_order(std::shared_ptr<ploutus::i::sender_i> trade_server, std::shared_ptr<ploutus::i::sender_i> signal_server);

                ~test_place_order_t(void);
                test_place_order_t(const test_place_order_t&) = delete;
                test_place_order_t& operator = (const test_place_order_t&) = delete;

                void init(const std::string& strategy_name);
                virtual void recv(const ploutus::protobuf::msg_t& msg) override final;

            private:
                void place_order(int volume, double price);
                void subscribe_symbol(const std::string& symbol);
                void order_update(const ploutus::protobuf::order_result_t order_result);

            private:
                int count_;
                double max_price_;
                double min_price_;
                std::string contract_;
                std::weak_ptr<ploutus::i::sender_i> signal_server_;
                std::shared_ptr<ploutus::i::sender_i> trade_server_;
            };
        }
    }
}
            
#endif
                        
                        
