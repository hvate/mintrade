/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 * @author Zhenyu Wu, Ping Xu 
 */
#ifndef __PLOUTUS_PRICER_STRATEGY_REGRESSION_T__
#define __PLOUTUS_PRICER_STRATEGY_REGRESSION_T__

#include "position_monitor_t.h"
#include "order_handler_t.h"
#include "losswin_handler_t.h"
#include "subscriber_t.h"
#include "protobuf/market_data_t.pb.h"
#include "protobuf/signal_t.pb.h"
#include "regression_stat_t.h"
#include "market_stat_t.h"
#include "../../time/trading_hours_t.h"
#include "../../protobuf/msg_t.h"
#include "../../i/sender_i.h"
#include "../../i/receptor_i.h"
#include "../../signal/signal_t.h"
#include "../../signal/market_data_t.h"

#include <mutex>
#include <memory>
#include <map>
#include <vector>

namespace ploutus
{
    namespace pricer
    {
        namespace strategy
        {
            class regression_t :
                public ploutus::i::receptor_i,
                public subscriber_t,
                public std::enable_shared_from_this<regression_t>
            {
                private:
                    regression_t(
                            const std::string & strategy_name,
                            std::shared_ptr<i::sender_i> trade_server,
                            std::shared_ptr<i::sender_i> signal_server);
                public:
                    static std::shared_ptr<regression_t> new_strategy(
                            const std::string & strategy_name,
                            const std::string & tradingday,
                            std::shared_ptr<ploutus::i::sender_i> trade_server,
                            std::shared_ptr<ploutus::i::sender_i> signal_server);

                    ~regression_t(void);
                    regression_t(const regression_t &) = delete;
                    regression_t & operator = (const regression_t &) = delete;

                    virtual void recv(const ploutus::protobuf::msg_t & msg) override final;
                    void show_status();
                    void show_position();
                    void show_pnl();
                    void show_param();
                    void show_risk();
                    void kill();
                    void set_max_loss(double max_loss);
                    void set_trade_size(int trade_size);     
                    void start();
                    void stop();
                    void freeze();
                    void unfreeze();
                    double get_pnl();
                    uint64_t get_lastupdate();
                    std::string get_trade_contract();
                    bool is_stop();
                    double get_slippage();
                    uint64_t get_count();
                    double get_pos_signal();
                    double get_neg_signal();
                private:
                    //INITIALIZATION
                    void init(const std::string & strategy, const std::string & tradingday);
                    void init_trade_symbol(
                        const std::string & strategy,
                        symbol_info_t & symbol);
                    void init_risk(
                        const std::string & strategy,
                        risk_param_t & param,
                        const symbol_info_t & symbol,
                        const uint64_t size);
                    void init_signal(const std::string & strategy);
                    void init_signal_param(const std::string & strategy, signal_param_t & param);
                    void init_bigsig_param(const std::string & strategy, bigsig_param_t & param);
                    void init_daily_param(const std::string & strategy, daily_param_t & param);
                    void init_swing_param(const std::string & strategy, swing_param_t & param);
                    void init_bar_interval_param(const std::string & strategy, bar_interval_param_t & param);
                    void init_volume_reverse_param(const std::string & strategy, volume_reverse_param_t & param);
                    void init_top_param(const std::string & strategy, top_param_t & param);
                    void init_bartop_param(const std::string & strategy, bartop_param_t & param);
                    void init_take_param(const std::string & strategy, take_param_t & param);
                    bool update_status(int status);
                    uint64_t update_signal(signal_param_t & signal_param, bool & updated);
                    void update_bigsig(bigsig_param_t & bigsig_param, const signal_stat_t & signal);
                    void update_mkt_status();
                    void update_time_status();
                    void update_trading_status();
                    //TAKE regression_t_take_logic
                    void take_md_logic();
                    void take_trading_logic();
                    void prepare_take_order(int64_t & tgt_vol, int64_t & cancel_vol);
                    void take_result_logic(int64_t volume, double price);
                    //FAST regression_t_fast_logic
                    void fast_md_logic();
                    static void fast_trading_logic(
                        std::string LOG,
                        regression_stat_t stat,
                        symbol_info_t symbol,
                        take_param_t param,
                        signal_stat_t * signal,
                        bigsig_stat_t * bigsig,
                        ploutus::signal::market_data_t * md,
                        std::shared_ptr<regression_t> strategy);
                    void fast_result_logic(int64_t volume, double price);
                    void fast_signal_logic();
                    //PATS regression_t_pats_logic
                    void pats_md_logic();
                    void pats_trading_logic();
                    void pats_result_logic(int64_t volume, double price);
                    //SWING regression_t_swing_logic
                    void swing_md_logic();
                    void swing_trading_logic();
                    void swing_result_logic(int64_t volume, double price);
                    //BAR_INTERVAL regression_t_bar_interval_logic
                    void bar_interval_md_logic();
                    void bar_interval_checkpoint_logic();
                    void bar_interval_result_logic(int64_t volume, double price);
                    void bar_interval_log_pnl();
                    //VOLUME_REVERSE regression_t_volume_reverse
                    void volume_reverse_md_logic();
                    void volume_reverse_checkpoint_logic();
                    void volume_reverse_result_logic(int64_t volume, double price);
                    void volume_reverse_log_pnl();
                    //VOLUME_BAR
                    void init_volume_bar_param(const std::string & strategy, volume_bar_param_t & param);
                    void volume_bar_md_logic();
                    void volume_bar_checkpoint_logic();
                    void volume_bar_result_logic(int64_t volume, double price);
                    void volume_bar_log_pnl();
                    //TOP regression_t_top_logic
                    void top_md_logic();
                    void top_open_logic();
                    void top_std_logic();
                    void top_sum_logic();
                    void top_result_logic(int64_t volume, double price);
                    //DAILY regression_t_daily_plain_logic
                    void daily_plain_md_logic();
                    void daily_plain_trading_logic();
                    void daily_plain_calc_score();
                    void daily_plain_result_logic(int64_t volume, double price);
                    //BARTOP
                    void bartop_md_logic();
                    void bartop_trading_logic();
                    void bartop_check_limit();
                    void bartop_result_logic(int64_t volume, double price);
                    //INTRADAY_VOLUME
                    void init_intraday_volume_param(const std::string & strategy, intraday_volume_param_t & param);
                    void intraday_volume_md_logic();
                    void intraday_volume_result_logic(int64_t volume, double price);
                    //pirnt info
                    void show_symbol();
                    void print_bigsig_param(const bigsig_param_t & param);
                    void print_signal_param(const signal_param_t & param);
                    void print_param(const daily_param_t & param);
                    void print_param(const swing_param_t & param);
                    void print_param(const bar_interval_param_t & param);
                    void print_param(const volume_reverse_param_t & param);
                    void print_param(const volume_bar_param_t & param);
                    void print_param(const top_param_t & param);
                    void print_param(const take_param_t & param);
                    void print_param(const bartop_param_t & param, uint64_t barsize);
                    void print_param(const intraday_volume_param_t & param);
                    void close_all_position();
                    bool is_ready();
                    void print_md();
                    void print_signal(const signal_param_t & param);
                    void print_bigsig(const bigsig_stat_t & bigsig);
                private:
                    std::shared_ptr<order_handler_t> order_handler_;
                    std::shared_ptr<losswin_handler_t> losswin_handler_;
                    std::string LOG_;
                    std::recursive_mutex m_;
                    symbol_info_t symbol_;
                    regression_stat_t stat_;
                    param_t param_;
                    risk_param_t risk_;

                    ploutus::time::trading_hours_t trading_hours_;
                    std::vector<ploutus::signal::signal_t *> signals_;
                    std::map<std::string, double> sig2coeff_;
                    std::vector<double> sample_signals_;
                    std::vector<uint64_t> losswin_order_id_;
                    ploutus::signal::market_data_t * md_;
                    std::vector<bar_t> bar_data_;
                    uint64_t exch_time_;
            };
        }
    }
}

#endif
