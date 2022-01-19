/*                                                                                                                                                                                                                 * Copyrights (c) 2017 Ping Xu                                                                                                                                                                                   * * All rights reserved.                                                                                                                                                                                            */
#ifndef __PLOUTUS_PRICER_STRATEGY_DELAY_TEST_T__
#define __PLOUTUS_PRICER_STRATEGY_DELAY_TEST_T__

#include "protobuf/market_data_t.pb.h"
#include "protobuf/order_t.pb.h"
#include "strategy_stat_t.h"
#include "../../protobuf/msg_t.h"
#include "../../i/sender_i.h"
#include "../../i/receptor_i.h"
#include "../../signal/signal_t.h"

#include <google/protobuf/text_format.h>
#include <vector>

namespace ploutus
{
    namespace pricer
    {
        namespace strategy
        {
            class delay_test_t:
                public ploutus::i::receptor_i,
                public std::enable_shared_from_this<delay_test_t>
            {
            private:
                delay_test_t(
                    std::shared_ptr<i::sender_i> trade_server,
                    std::shared_ptr<i::sender_i> signal_server,
                    std::string symbol,
                    int delay,
                    int interval,
                    int total_ticks,
                    int up_down_tick);
            public:
                static std::shared_ptr<delay_test_t> new_delay_tester(
                    std::shared_ptr<ploutus::i::sender_i> trade_server,
                    std::shared_ptr<ploutus::i::sender_i> signal_server,
                    std::string symbol,
                    int delay,
                    int interval,
                    int total_ticks,
                    int up_down_tick);

                ~delay_test_t(void);
                delay_test_t(const delay_test_t &) = delete;
                delay_test_t & operator = (const delay_test_t &) = delete;

                virtual void recv(const ploutus::protobuf::msg_t & msg) override final;
                void subscribe_symbol(const std::string & symbol);
            private:
                void unsubscribe_symbol();
                void stop_test();
                void place_order(double price);
                void order_update(const ploutus::protobuf::order_result_t order_result);
            private:
                std::shared_ptr<ploutus::i::sender_i> trade_server_;
                std::weak_ptr<ploutus::i::sender_i> signal_server_;
                int delay_;
                int interval_;
                int total_ticks_;
                int up_down_tick_;
                std::string contract_;
                double ticksize_;
                int count_;
                std::vector<uint64_t> place_order_times_;
                std::vector<uint64_t> order_response_times_;
            };
        }
    }
}
            
#endif
                        
                        
