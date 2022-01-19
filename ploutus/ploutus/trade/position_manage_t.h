/* 2016 Ping Xu
 * All rights reserved.
 */
#ifndef __PLOUTUS_OMS_POSITION_MANAGE_T__
#define __PLOUTUS_OMS_POSITION_MANAGE_T__

#include "order_handler_i.h"

#include <memory>
#include <mutex>
#include <map>
#include <string>

namespace ploutus
{
    namespace trade
    {
        class position_manage_t final: public order_handler_i
        {
            public:
                struct config_t
                {
                    double remain_margin;
                    int default_max_size;
                    int default_max_net_size;
                    std::map<std::string, double> contract2max_net_size;
                    std::map<std::string, double> contract2max_size;
                    std::map<std::string, double> contract2margin;
                    std::map<std::string, double> contract2closeOrder;
                };
            private:
                position_manage_t(
                    const std::shared_ptr<order_handler_i> & handler,
                    bool allow_close_today);
                virtual bool pre_place_order(
                        protobuf::place_order_t & order,
                        protobuf::order_result_t & result) override;
                virtual bool post_place_order(
                        protobuf::place_order_t & order,
                        protobuf::order_result_t & result,
                        const bool success) override;
                virtual void pre_on_result(
                        protobuf::order_result_t & result) override;
                virtual void post_on_result(
                        protobuf::order_result_t & result) override;
                virtual void on_position(
                        const protobuf::query_position_t &pos) override;
                virtual void on_capital(
                        const protobuf::query_customercapital_t &cap) override;

                bool check_max_size(
                    const std::string & contract,
                    const int64_t volume);
                bool check_margin(
                    const std::string & contract,
                    const int64_t volume,
                    const double price);
                void get_direction(
                    const std::string & contract,
                    const int64_t volume,
                    const double price,
                    const protobuf::place_order_t_direction_t & origin_direction,
                    protobuf::place_order_t_direction_t & direction);
                void add_processing_volume(
                    const std::string & contract,
                    protobuf::place_order_t_direction_t direction,
                    const int64_t volume,
                    const bool is_undo = false);
            public:
                static std::shared_ptr<position_manage_t> new_position_manager(
                    bool allow_close_today,
                    const std::shared_ptr<order_handler_i> & handler = std::shared_ptr<order_handler_i>());
                ~position_manage_t(void);
                position_manage_t(const position_manage_t &) = delete;
                position_manage_t & operator = (const position_manage_t &) = delete;

                void reset_margin(long diff);
                void reload_config();
                void reload_position();
                void print_positions(
                    const std::string & contract);
            private:
                /**
                 * BUY   volume>0 open
                 * SELL  volume<0 close
                 * SHORT volume<0 open
                 * COVER volume>0 close
                 */
                struct position_t
                {
                    position_t():
                        bought_yesterday{0},
                        shorten_yesterday{0},
                        bought{0},
                        shorten{0},
                        buying{0},
                        shorting{0},
                        selling_yesterday{0},
                        covering_yesterday{0},
                        selling{0},
                        covering{0},
                        max_pos{0},
                        margin_cost{0},
                        margin_price{0},
                        already_open{false}
                    {
                    }
                    int64_t bought_yesterday;
                    int64_t shorten_yesterday;
                    int64_t bought;
                    int64_t shorten;
                    int64_t buying;
                    int64_t shorting;
                    int64_t selling_yesterday;
                    int64_t covering_yesterday;
                    int64_t selling;
                    int64_t covering;
                    int64_t max_pos; //init max side pos
                    int64_t margin_cost;
                    double margin_price; //current price for calculate margin cost
                    bool already_open;
                };
            private:
                config_t config_;
                bool allow_close_today_;
                std::map<std::string, position_t> positions_;
                std::mutex mutex_;
        };
    }
}

#endif
