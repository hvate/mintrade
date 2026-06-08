/*
 * 2026 Hvate
 * All rights reserved.
 */

#ifndef __PLOUTUS_PRICER_STRATEGY_LOSSWIN_HANDLER_T__
#define __PLOUTUS_PRICER_STRATEGY_LOSSWIN_HANDLER_T__

#include "order_handler_t.h"
#include "protobuf/order_t.pb.h"
#include "ploutus/interface/receptor_i.h"
#include "ploutus/signal/market_data_t.h"

#include <map>
#include <set>
#include <mutex>
#include <atomic>
#include <memory>
#include <vector>
#include <unordered_map>

namespace ploutus
{
    namespace pricer
    {
        namespace strategy
        {
            class losswin_handler_t : public i::receptor_wchain_i, public std::enable_shared_from_this<losswin_handler_t>
            {
            private:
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

                losswin_handler_t(std::shared_ptr<order_handler_t> order_handler);
                losswin_handler_t(std::shared_ptr<order_handler_t> order_handler, double multiplier);
                static std::shared_ptr<losswin_handler_t> get_losswin(const std::string& key, std::shared_ptr<order_handler_t> order_handler);

                ~losswin_handler_t(void);
                losswin_handler_t(const losswin_handler_t&) = delete;
                losswin_handler_t& operator=(const losswin_handler_t&) = delete;


                void subscribe();
                void unsubscribe();
                /**
                 * @return local id
                 */
                uint64_t place_limit_order(uint64_t timestamp, int64_t volume, double target_px, double profit_px, double loss_px);

                uint64_t place_market_order(uint64_t timestamp, int64_t volume, double profit_px, double loss_px);

                /**
                 * Only need to do profit & loss orders
                 */
                uint64_t place_win_order(uint64_t timestamp, int64_t volume, double filled_price, double profit_px, double loss_px);
                /**
                 * Only need to do loss orders
                 */
                uint64_t place_loss_order(uint64_t timestamp, int64_t volume, double filled_px, double loss_px);

                /**
                 * place a set of orders
                 */
                void place_adjust_orders(uint64_t timestamp, int64_t volume, double target_px, double take_profit, double stop_loss, double ticksize, double (&adjust)[5], std::vector<uint64_t>& order_id, std::string& tag);
                void stop_order(uint64_t local_id);
                void terminate(uint64_t ticks);
                void log_summary(std::vector<uint64_t>& base_id);
                std::shared_ptr<order_handler_t> get_order_handler();
                void log_order(uint64_t local_id, order_stat_t& stat);
                virtual void recv(const ploutus::protobuf::msg_t& msg) override;

            private:
                void place_flat(const record_t& base, int64_t volume);
                void place_profit(const record_t& base, int64_t volume);
                void place_terminate(void);
                void stop_order_nolock(uint64_t local_id);
                bool is_order_done(uint64_t local_id);
                void remove_order(uint64_t local_id);
                void check_and_flat_order(uint64_t local_id);
                int64_t calc_order_position(uint64_t local_id);

                void handle_market();
                /**
                 * @return non new/accept trade result
                 */
                void handle_new_order(const ploutus::protobuf::order_result_t& result);
                bool handle_result(const ploutus::protobuf::order_result_t& result, ploutus::protobuf::order_result_t& local_result);
                /**
                 * @return if new order is made
                 */
                bool handle_base_order(const ploutus::protobuf::order_result_t& result, ploutus::protobuf::order_result_t& local_result);

            private:
                class dual_unique_index_t {
                public:
                    void insert(const record_t& record) {
                        by_lid_[record.lid] = record;
                        by_rid_[record.rid] = record.lid;
                    }

                    void erase_by_lid(uint64_t lid) {
                        const auto it = by_lid_.find(lid);
                        if (it == by_lid_.end()) {
                            return;
                        }
                        by_rid_.erase(it->second.rid);
                        by_lid_.erase(it);
                    }

                    template <typename Fn>
                    void modify_by_lid(uint64_t lid, Fn fn) {
                        const auto it = by_lid_.find(lid);
                        if (it == by_lid_.end()) {
                            return;
                        }
                        fn(it->second);
                        by_rid_[it->second.rid] = it->second.lid;
                    }

                    template <typename Fn>
                    void modify_by_rid(uint64_t rid_key, Fn fn) {
                        const auto rid_it = by_rid_.find(rid_key);
                        if (rid_it == by_rid_.end()) {
                            return;
                        }
                        modify_by_lid(rid_it->second, fn);
                    }

                    struct lid_index {
                        dual_unique_index_t& parent;

                        struct iterator {
                            std::unordered_map<uint64_t, record_t>::iterator it;

                            record_t& operator*() const { return it->second; }
                            record_t* operator->() const { return &it->second; }
                            friend bool operator==(const iterator& lhs, const iterator& rhs) {
                                return lhs.it == rhs.it;
                            }

                            friend bool operator!=(const iterator& lhs, const iterator& rhs) {
                                return !(lhs == rhs);
                            }
                            iterator& operator++() {
                                ++it;
                                return *this;
                            }
                        };

                        iterator find(uint64_t lid) { return iterator{parent.by_lid_.find(lid)}; }
                        iterator end() { return iterator{parent.by_lid_.end()}; }
                        iterator begin() { return iterator{parent.by_lid_.begin()}; }

                        void erase(iterator it) { parent.erase_by_lid(it.it->first); }
                        void erase(uint64_t lid) { parent.erase_by_lid(lid); }

                        template <typename Fn>
                        void modify(iterator it, Fn fn) { parent.modify_by_lid(it.it->first, fn); }
                    };

                    struct rid_index {
                        dual_unique_index_t& parent;

                        struct iterator {
                            std::unordered_map<uint64_t, record_t>::iterator it;

                            record_t& operator*() const { return it->second; }
                            record_t* operator->() const { return &it->second; }
                            friend bool operator==(const iterator& lhs, const iterator& rhs) {
                                return lhs.it == rhs.it;
                            }
                            friend bool operator!=(const iterator& lhs, const iterator& rhs) {
                                return !(lhs == rhs);
                            }
                            iterator& operator++() {
                                ++it;
                                return *this;
                            }
                        };

                        iterator find(uint64_t rid_key) {
                            const auto rid_it = parent.by_rid_.find(rid_key);
                            if (rid_it == parent.by_rid_.end()) {
                                return iterator{parent.by_lid_.end()};
                            }
                            return iterator{parent.by_lid_.find(rid_it->second)};
                        }

                        iterator end() { return iterator{parent.by_lid_.end()}; }
                        iterator begin() { return iterator{parent.by_lid_.begin()}; }

                        template <typename Fn>
                        void modify(iterator it, Fn fn) { parent.modify_by_lid(it.it->first, fn); }
                    };

                    lid_index by_lid() { return lid_index{*this}; }
                    rid_index by_rid() { return rid_index{*this}; }

                private:
                    std::unordered_map<uint64_t, record_t> by_lid_;
                    std::unordered_map<uint64_t, uint64_t> by_rid_;
                };

                std::mutex mutex_;
                dual_unique_index_t records_;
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
