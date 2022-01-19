/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 * @author Zyan Wu
 */
#ifndef __PLOUTUS_PRICER_STRATEGY_LOSSWIN_HANDLER_T__
#define __PLOUTUS_PRICER_STRATEGY_LOSSWIN_HANDLER_T__

#include "order_handler_t.h"
#include "../../i/receptor_i.h"
#include "../../signal/market_data_t.h"
#include "protobuf/order_t.pb.h"

#include <mutex>
#include <memory>
#include <boost/multi_index_container.hpp>
#include <boost/multi_index/member.hpp>
#include <boost/multi_index/ordered_index.hpp>
#include <map>
#include <set>
#include <vector>
#include <atomic>

namespace ploutus
{
    namespace pricer
    {
        namespace strategy
        {
            class losswin_handler_t:
                public i::receptor_wchain_i,
                public std::enable_shared_from_this<losswin_handler_t>
            {
            private:
                struct rid {};
                struct lid {};
                struct record_t
                {
                    uint64_t rid = 0;
                    uint64_t lid = 0;
                    bool is_term;
                    bool is_profit;
                    bool is_stopped;
                    bool is_market;
                    int64_t volume;
                    double target_px;
                    double profit_px;
                    double loss_px;
                    std::vector<uint64_t> related_ids;
                    ploutus::protobuf::order_result_t result;
                };
            public:
                struct order_stat_t
                {
                    double target_px;
                    double target_qty;
                    double profit_px;
                    double profit_qty;
                    double flat_px;
                    double flat_qty;
                };

                losswin_handler_t(
                        std::shared_ptr<order_handler_t> order_handler);

                losswin_handler_t(
                        std::shared_ptr<order_handler_t> order_handler,
                        double multiplier);

                static std::shared_ptr<losswin_handler_t> get_losswin(
                        const std::string & key,
                        std::shared_ptr<order_handler_t> order_handler);

                ~losswin_handler_t(void);
                losswin_handler_t(const losswin_handler_t &) = delete;
                losswin_handler_t & operator=(const losswin_handler_t &) = delete;


                void subscribe();
                void unsubscribe();
                /**
                 * @return local id
                 */
                uint64_t place_limit_order(
                    uint64_t timestamp,
                    int64_t volume,
                    double target_px,
                    double profit_px,
                    double loss_px);

                uint64_t place_market_order(
                    uint64_t timestamp,
                    int64_t volume,
                    double profit_px,
                    double loss_px);

                /**
                 * Only need to do profit & loss orders
                 */
                uint64_t place_win_order(
                    uint64_t timestamp,
                    int64_t volume,
                    double filled_price,
                    double profit_px,
                    double loss_px);
                /**
                 * Only need to do loss orders
                 */
                uint64_t place_loss_order(
                    uint64_t timestamp,
                    int64_t volume,
                    double filled_px,
                    double loss_px);

                /**
                 * place a set of orders
                 */
                void place_adjust_orders(
                    uint64_t timestamp,
                    int64_t volume,
                    double target_px,
                    double take_profit,
                    double stop_loss,
                    double ticksize,
                    double (&adjust)[5],
                    std::vector<uint64_t> & order_id,
                    std::string & tag);
                void stop_order(uint64_t local_id);
                void terminate(uint64_t ticks);
                void log_order(uint64_t local_id, order_stat_t & stat);
                void log_summary(std::vector<uint64_t> & base_id);
                std::shared_ptr<order_handler_t> get_order_handler();
                
                virtual void recv(const ploutus::protobuf::msg_t & msg) override;

            private:
                void place_profit(
                        const record_t & base,
                        int64_t volume);
                void place_flat(
                        const record_t & base,
                        int64_t volume);
                void place_terminate(void);
                void stop_order_nolock(uint64_t local_id);
                bool is_order_done(uint64_t local_id);
                void remove_order(uint64_t local_id);
                int64_t calc_order_position(uint64_t local_id);
                void check_and_flat_order(uint64_t local_id);

                void handle_market();
                /**
                 * @return non new/accept trade result
                 */
                bool handle_result(
                        const ploutus::protobuf::order_result_t & result,
                        ploutus::protobuf::order_result_t & local_result);
                void handle_new_order(
                        const ploutus::protobuf::order_result_t & result);
                /**
                 * @return if new order is made
                 */
                bool handle_base_order(
                        const ploutus::protobuf::order_result_t & result,
                        ploutus::protobuf::order_result_t & local_result);
            private:
                std::mutex mutex_;
                boost::multi_index_container<
                    record_t,
                    boost::multi_index::indexed_by<
                        boost::multi_index::ordered_unique<
                            boost::multi_index::tag<rid>,
                            BOOST_MULTI_INDEX_MEMBER(record_t, uint64_t, rid)>,
                        boost::multi_index::ordered_unique<
                            boost::multi_index::tag<lid>,
                            BOOST_MULTI_INDEX_MEMBER(record_t, uint64_t, lid)>>> records_;

                std::map<uint64_t, record_t> profits_, flats_;
                std::map<uint64_t, int64_t> to_profits_, to_flats_;
                std::set<uint64_t> to_places_;

                std::shared_ptr<order_handler_t> order_handler_;
                signal::market_data_t * market_data_;
                std::string tag_;
                std::string contract_;
                double multiplier_;
                uint64_t last_local_id_;
                std::map<uint64_t, order_stat_t> removed_orders_;

                record_t new_record_;
                uint64_t local_id_;
                std::atomic<uint64_t> term_ticks_{0};
                std::atomic<int64_t> term_flat_{0};
                std::set<uint64_t> terms_;
                int64_t term_vol_{0};
                double term_turnover_{0};
            };

        }
    }
}

#endif
