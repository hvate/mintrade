/* 
 * Copyright 2017 YanYun Tech Co., Ltd.    
 * All rights reserved.
 * @author, Ping Xu   
 */
#ifndef __PLOUTUS_PRICER_STRATEGY_ORDER_HANDLER_T__
#define __PLOUTUS_PRICER_STRATEGY_ORDER_HANDLER_T__

#include "../../i/sender_i.h"
#include "../../i/receptor_i.h"
#include "protobuf/order_t.pb.h"
#include "../../signal/market_data_t.h"
#include "position_monitor_t.h"

#include <mutex>
#include <memory>
#include <map>
#include <atomic>

namespace ploutus
{
    namespace pricer
    {
        namespace strategy
        {
            
            class order_handler_t:
                public i::receptor_wchain_i,
                public std::enable_shared_from_this<order_handler_t>
            {
            public:
                typedef protobuf::place_order_t_time_condition_t time_cond_t;
            public:
                order_handler_t(
                        const std::string & contract,
                        const std::string & log_tag,
                        double ticksize,
                        std::shared_ptr<position_monitor_t> position_monitor,
                        std::shared_ptr<ploutus::i::sender_i> trade_server,
                        std::shared_ptr<ploutus::i::sender_i> signal_server); 
                order_handler_t(
                        const std::string & strategy_name,
                        std::shared_ptr<ploutus::i::sender_i> trade_server,
                        std::shared_ptr<ploutus::i::sender_i> signal_server);
                ~order_handler_t(void);
                order_handler_t(const order_handler_t &) = delete;

                void subscribe();
                void subscribe_from_losswin(std::shared_ptr<i::receptor_i> receptor);
                void unsubscribe();
                void unsubscribe_from_losswin(std::shared_ptr<i::receptor_i> receptor);
                void set_chain(std::shared_ptr<i::receptor_i> receptor, bool only_chain_traded = true);
                void gfd_limit_order(
                    uint64_t timestamp,
                    int64_t volume,
                    double price);
                void smart_market_order(
                    uint64_t timestamp,
                    int64_t volume);
                void smart_limit_order(
                    uint64_t timestamp,
                    int64_t volume);
                void aggressive_limit_order(
                    uint64_t timestamp,
                    int64_t volume);
                void place_limit_order(
                    uint64_t timestamp,
                    int64_t volume,
                    double price,
                    time_cond_t time_cond);
                void cancel_all_orders();
                void cancel_all_bids();
                void cancel_all_asks();
                void cancel_orders(bool is_bid, bool is_greater, double price);
                void cancel_bid_orders(double best_bid);
                void cancel_ask_orders(double best_ask);

                virtual void recv(const ploutus::protobuf::msg_t & msg) override;

                void log();
                bool has_bid(double bid);
                bool has_ask(double ask);
                bool has_bid();
                bool has_ask();
                bool has_order();
                uint64_t get_last_order_time();
                uint64_t get_order_number();
                uint64_t get_cancel_count();

                position_monitor_t::position_t get_position()
                {
                    return position_monitor_->get_position();
                }
                void log_position()
                {
                    position_monitor_->log(tag_);
                }
                void log_position(const std::string & prefix)
                {
                    position_monitor_->log(prefix);
                }
                void cancel_limit_order(uint64_t local_id);
                std::string get_tag();
                std::string get_strat();
                std::string get_contract();
                double get_ticksize();
            private:
                void add_order(
                        const ploutus::protobuf::order_result_t result);
                void remove_order(uint64_t local_id);
            private:
                struct order_info_t
                {
                    uint64_t local_id;
                    std::string exchange_id;
                    int64_t volume;
                    double price;
                    int64_t stat;
                };
            private:
                std::recursive_mutex mutex_;
                std::map<uint64_t, order_info_t> bid_orders_;
                std::map<uint64_t, order_info_t> ask_orders_;
                std::string contract_;
                std::string strat_name_;
                std::string tag_;
                double ticksize_;
                std::shared_ptr<ploutus::i::sender_i> trade_server_;
                std::weak_ptr<ploutus::i::sender_i> signal_server_;
                std::shared_ptr<position_monitor_t> position_monitor_;
                signal::market_data_t * market_data_;
                std::atomic<uint64_t> last_order_time_;
                std::atomic<uint64_t> order_number_;
                std::atomic<uint64_t> cancel_count_;
                std::atomic<bool> only_chain_traded_;
            };
                
        }
    }
}

#endif
