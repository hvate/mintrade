/*
 * Copyrights (c) 2017 Ping Xu
 */

#include "regression_t.h"
#include "../../log/logger_t.h"
#include "../../utils/signal_parser_t.h"
#include "../../utils/symbol_parser_t.h"
#include "../../utils/strategy_parser_t.h"
#include "../../time/trading_hours_t.h"
#include "regression_stat_t.h"
#include "utils.h"
#include "../../time/utils.h"

using namespace ploutus::pricer::strategy;
using ploutus::log::logger_t;
using ploutus::utils::signal_parser_t;
using ploutus::utils::symbol_parser_t;
using ploutus::utils::strategy_parser_t;
using ploutus::time::trading_hours_t;
using ploutus::pricer::strategy::symbol_info_t;
using ploutus::pricer::strategy::bigsig_param_t;
using ploutus::pricer::strategy::take_param_t;
using ploutus::pricer::strategy::swing_param_t;
using ploutus::pricer::strategy::daily_param_t;
using ploutus::pricer::strategy::regression_stat_t;
using ploutus::time::str2nano;

using std::string;

void regression_t::init_trade_symbol(
    const string & strategy,
    symbol_info_t & symbol)
{
    string s = strategy_parser_t::get_string_param(strategy, "trade_symbol");
    symbol.symbol = s;
    symbol.contract = symbol_parser_t::get_contract(s);
    symbol.ticksize = symbol_parser_t::get_ticksize(s);
    symbol.multiplier = symbol_parser_t::get_multiplier(s);
    symbol.max_price = symbol_parser_t::get_max_price(s);
    symbol.min_price = symbol_parser_t::get_min_price(s);
    symbol.soft_alert = strategy_parser_t::get_double_param(strategy, "soft_alert") * symbol.ticksize;
    symbol.hard_alert = strategy_parser_t::get_double_param(strategy, "hard_alert") * symbol.ticksize;
    symbol.max_min_ready = strategy_parser_t::has_param(strategy, "has_max_min");
    subscribe_symbol(symbol_.symbol, shared_from_this());
}

void regression_t::init_risk(
    const string & strategy,
    risk_param_t & param,
    const symbol_info_t & symbol,
    const uint64_t size)
{
    assert(strategy_parser_t::has_param(strategy, "max_loss") &&
           strategy_parser_t::has_param(strategy, "unrealized_max_loss"));
    
    param.max_loss = strategy_parser_t::get_double_param(strategy, "max_loss")
        * symbol.ticksize * symbol.multiplier * size;
    param.unrealized_max_loss = strategy_parser_t::get_double_param(stat_.strategy_name, "unrealized_max_loss")
        * symbol.ticksize * symbol.multiplier * size;
    
}

void regression_t::init_bigsig_param(const string & strategy, bigsig_param_t & param)
{
    assert(strategy_parser_t::has_param(strategy, "big_sig_pos") &&
           strategy_parser_t::has_param(strategy, "big_sig_neg") &&
           strategy_parser_t::has_param(strategy, "big_sig_type"));

    if (strategy_parser_t::get_string_param(strategy, "big_sig_type")=="fixed")
    {
        //we dont need pos_mult and neg_mult here
        param.is_fixed_thr = true;
        param.is_ready = true;
        param.pos_thr = strategy_parser_t::get_double_param(strategy, "big_sig_pos");
        param.neg_thr = strategy_parser_t::get_double_param(strategy, "big_sig_neg");
        param.pos_mult = NAN;
        param.neg_mult = NAN;
    }
    else if (strategy_parser_t::get_string_param(strategy, "big_sig_type")=="max_open")
    {
        // when we estimate big sig threshold with max values in open values
        // we use big_sig_pos and big_sig_neg as multipliers
        param.is_fixed_thr = false;
        param.is_ready = false;
        param.pos_thr = NAN;
        param.neg_thr = NAN;
        param.pos_mult = std::abs(strategy_parser_t::get_double_param(strategy, "big_sig_pos"));
        param.neg_mult = std::abs(strategy_parser_t::get_double_param(strategy, "big_sig_neg"));
        param.sample_size = strategy_parser_t::get_uint64_param(strategy, "signal_sample_size");
    }
    else
    {
        assert(false);
    }

    if (strategy_parser_t::has_param(strategy, "big_sig_valid_check"))
    {
        param.valid_check = strategy_parser_t::get_uint64_param(strategy, "big_sig_valid_check");
    }
    else
    {
        param.valid_check = 0L;
    }
    //md_time, bigsig_time, bigsig_value, bigsig_px, valid
    param.bigsig = {0L, 0L, NAN, NAN, false};
}

void regression_t::init_swing_param(
    const string & strategy,
    swing_param_t & param)
{
    assert(strategy_parser_t::has_param(strategy, "take")
           && strategy_parser_t::has_param(strategy, "stop_loss")
           && strategy_parser_t::has_param(strategy, "take_profit"));
        
    param.take = strategy_parser_t::get_double_param(strategy, "take");
    param.stop_loss = strategy_parser_t::get_double_param(strategy, "stop_loss");
    param.take_profit = strategy_parser_t::get_double_param(strategy, "take_profit");
    param.trailing_px = NAN;
}

void regression_t::init_signal_param(
    const string & strategy,
    signal_param_t & param)
{
    assert(strategy_parser_t::has_param(strategy, "model_type"));
    std::string model_type = strategy_parser_t::get_string_param(strategy, "model_type");
    param.is_delta_model = (model_type=="delta");
    param.use_exch_time = true;
    if (strategy_parser_t::has_param(strategy, "signal_time"))
    {
        std::string signal_time = strategy_parser_t::get_string_param(strategy, "signal_time");
        param.use_exch_time = (signal_time=="exchange");
    }
    //lastupdate, md_time, local_time,  signal_value, raw_value, mid_px
    param.last_signal = {0L, 0L, 0L, NAN, NAN, NAN};
    param.cmpl_signal = {0L, 0L, 0L, NAN, NAN, NAN};
}

void regression_t::init_signal(const string & strategy)
{
    assert(strategy_parser_t::has_param(strategy, "signals"));
    sig2coeff_ = strategy_parser_t::get_map_param(strategy, "signals");

    stat_.signal_ready = sig2coeff_.size();
    std::vector<string> related;
    for (auto it : sig2coeff_)
    {
        subscribe_signal(it.first, shared_from_this());
        if (signal_parser_t::has_port(it.first))
        {
            if (std::find(related.begin(), related.end(), signal_parser_t::get_port(it.first))==related.end())
            {
                related.push_back(signal_parser_t::get_port(it.first));
            }
        }
        if (signal_parser_t::has_dep(it.first))
        {
            if (std::find(related.begin(), related.end(), signal_parser_t::get_dep(it.first))==related.end())
            {
                related.push_back(signal_parser_t::get_dep(it.first));
            }
        }
    }
    logger_t::info("{} {} signals has been be subscribed related size {}",
                   LOG_, sig2coeff_.size(), related.size());
}

static inline void init_trading_hours(
    const string & strategy,
    trading_hours_t & trading_hours)
{
    assert(strategy_parser_t::has_param(strategy, "stime")
           && strategy_parser_t::has_param(strategy, "etime")
           && strategy_parser_t::has_param(strategy, "trading_hours"));

    string stime = strategy_parser_t::get_string_param(strategy, "stime");
    string etime = strategy_parser_t::get_string_param(strategy, "etime");
    std::vector<string> hours = strategy_parser_t::get_str_vec_param(strategy, "trading_hours");
    if (!strategy_parser_t::has_param(strategy, "force_flat_seconds"))
    {
        //no force flat
        trading_hours.set_trading_hours(hours, stime, etime);
        return;
    }

    uint64_t force_flat_seconds = strategy_parser_t::get_uint64_param(strategy, "force_flat_seconds");
    if (!strategy_parser_t::has_param(strategy, "force_flat_times"))
    {
        //force flat before all close times
        trading_hours.set_trading_hours(hours, stime, etime, force_flat_seconds);
    }
    else
    {
        std::vector<string> force_flat_times = strategy_parser_t::get_str_vec_param(strategy, "force_flat_times");
        trading_hours.set_trading_hours(hours, stime, etime, force_flat_times, force_flat_seconds);
    }
}

void regression_t::init(const string & strategy_name, const string & tradingday)
{
    logger_t::info("[Strategy]: Initializing strategy {}", strategy_name);
    stat_.strategy_name = strategy_name;
    stat_.tradingday = tradingday;
    LOG_ = "[Strategy " + strategy_name + "]";
    stat_.count = 0L;

    // must be set before init_trade_symbol
    // init_trade_symbol may change status
    stat_.trading_status = regression_stat_t::INIT;
    stat_.mkt_status = strategy_parser_t::has_param(strategy_name, "has_max_min") ?
        regression_stat_t::NORMAL : regression_stat_t::NO_MAX_MIN;
    stat_.time_status = regression_stat_t::BEFORE_OPEN;
    stat_.market_ready = false;

    /*
    init_trade_symbol(strategy_name, symbol_);
    stat_.size = strategy_parser_t::get_uint64_param(strategy_name, "size");
    init_risk(strategy_name, risk_, symbol_, stat_.size);
    
    assert(strategy_parser_t::has_param(strategy_name, "freeze_seconds"));
    stat_.resume_time = 0L;
    stat_.freeze_seconds = strategy_parser_t::get_uint64_param(strategy_name, "freeze_seconds");
    logger_t::info("{} resume time, {} freeze seconds {}",
                   LOG_, stat_.resume_time, stat_.freeze_seconds);
    */

    assert(strategy_parser_t::has_param(strategy_name, "pricer_type"));
    string pricer_type = strategy_parser_t::get_string_param(strategy_name, "pricer_type");

    stat_.use_losswin = false;
    if (pricer_type == "SAME_TICK_PATS")
    {
        stat_.pricer_type = regression_stat_t::SAME_TICK_PATS;
        stat_.use_signal = true;
        stat_.use_bigsig = true;
    }
    else if (pricer_type == "SAME_TICK_TAKER")
    {
        stat_.pricer_type = regression_stat_t::SAME_TICK_TAKER;
        stat_.use_signal = true;
        stat_.use_bigsig = true;
        param_.type = param_t::TAKE;
        init_take_param(strategy_name, param_.data.take);
    }
    else if (pricer_type == "NEXT_TICK_MR")
    {
        stat_.pricer_type = regression_stat_t::NEXT_TICK_MR;
        stat_.use_signal = true;
        stat_.use_bigsig = true;
        param_.type = param_t::TAKE;
        init_take_param(strategy_name, param_.data.take);
    }
    else if (pricer_type == "NEXT_TICK_MR_BIG_SIG")
    {
        stat_.pricer_type = regression_stat_t::NEXT_TICK_MR_BIG_SIG;
        stat_.use_signal = true;
        stat_.use_bigsig = true;
        param_.type = param_t::TAKE;
        init_take_param(strategy_name, param_.data.take);
    }
    else if (pricer_type == "NEXT_TICK_SWING")
    {
        stat_.pricer_type = regression_stat_t::NEXT_TICK_SWING;
        stat_.use_signal = true;
        stat_.use_bigsig = true;
        param_.type = param_t::SWING;
        init_swing_param(strategy_name, param_.data.swing);
    }
    else if (pricer_type == "BAR_INTERVAL")
    {
        stat_.pricer_type = regression_stat_t::BAR_INTERVAL;
        stat_.use_signal = true;
        stat_.use_losswin = true;
        param_.type = param_t::BAR_INTERVAL;
        init_bar_interval_param(strategy_name, param_.data.bar_interval);
    }
    else if (pricer_type == "VOLUME_BAR")
    {
        stat_.pricer_type = regression_stat_t::VOLUME_BAR;
        stat_.use_signal = true;
        stat_.use_losswin = true;
        param_.type = param_t::VOLUME_BAR;
        init_volume_bar_param(strategy_name, param_.data.volume_bar);
    }
    else if (pricer_type == "VOLUME_REVERSE")
    {
        stat_.pricer_type = regression_stat_t::VOLUME_REVERSE;
        stat_.use_signal = true;
        stat_.use_losswin = true;
        param_.type = param_t::VOLUME_REVERSE;
        init_volume_reverse_param(strategy_name, param_.data.volume_reverse);
    }
    else if (pricer_type.find("NEXT_TICK_TOP")!=std::string::npos)
    {
        stat_.pricer_type = regression_stat_t::NEXT_TICK_TOP;
        stat_.use_signal = true;
        stat_.use_losswin = true;
        param_.type = param_t::TOP;
        init_top_param(strategy_name, param_.data.top);
    }
    else if (pricer_type == "EARLY_NEXT_TICK_MR")
    {
        stat_.pricer_type = regression_stat_t::EARLY_NEXT_TICK_MR;
        stat_.use_signal = true;
        stat_.use_bigsig = true;
        param_.type = param_t::TAKE;
        init_take_param(strategy_name, param_.data.take);
    }
    else if (pricer_type == "DAILY_PLAIN")
    {
        stat_.pricer_type = regression_stat_t::DAILY_PLAIN;
        stat_.use_signal = false;
        stat_.use_bigsig = false;
        param_.type = param_t::DAILY;
        init_daily_param(strategy_name, param_.data.daily);
    }
    else if (pricer_type == "BAR_TOP")
    {
        stat_.pricer_type = regression_stat_t::BAR_TOP;
        stat_.use_signal = true;
        param_.type = param_t::BARTOP;
        assert(strategy_parser_t::has_param(strategy_name, "bar_size"));
        param_.bar_size = strategy_parser_t::get_uint64_param(strategy_name, "bar_size");
        init_bartop_param(strategy_name, param_.data.bartop);
    }
    else if (pricer_type == "INTRADAY_VOLUME")
    {
        stat_.pricer_type = regression_stat_t::INTRADAY_VOLUME;
        stat_.use_signal = false;
        stat_.use_bigsig = false;
        stat_.use_losswin = true;
        stat_.signal_ready = 0;
        param_.type = param_t::INTRADAY_VOLUME;
        init_intraday_volume_param(strategy_name, param_.data.intraday_volume);
    }
    else
    {
        logger_t::erro("{} UNKNOWN pricer type {}", LOG_, pricer_type);
        pricer_type = "";
    }
    assert(pricer_type!="");

    init_trade_symbol(strategy_name, symbol_);
    stat_.size = strategy_parser_t::get_uint64_param(strategy_name, "size");
    init_risk(strategy_name, risk_, symbol_, stat_.size);

    assert(strategy_parser_t::has_param(strategy_name, "freeze_seconds"));
    stat_.resume_time = 0L;
    stat_.freeze_seconds = strategy_parser_t::get_uint64_param(strategy_name, "freeze_seconds");
    logger_t::info("{} resume time, {} freeze seconds {}",
                   LOG_, stat_.resume_time, stat_.freeze_seconds);
    
    if (stat_.use_signal)
    {
        init_signal_param(strategy_name, param_.signal_param);
        init_signal(strategy_name);
    }
    if (stat_.use_bigsig)
    {
        init_bigsig_param(strategy_name, param_.bigsig_param);
    }
    init_trading_hours(strategy_name, trading_hours_);
    exch_time_ = 0L;

    assert(strategy_parser_t::has_param(strategy_name, "exec_mode"));
    string exec_mode = strategy_parser_t::get_string_param(strategy_name, "exec_mode");
    if (exec_mode=="LIMIT")
    {
        stat_.exec_mode = regression_stat_t::LIMIT;
    }
    else if (exec_mode=="AG_LIMIT")
    {
        stat_.exec_mode = regression_stat_t::AG_LIMIT;
    }
    else if (exec_mode=="MARKET")
    {
        stat_.exec_mode = regression_stat_t::MARKET;
    }
    else if (exec_mode=="GFD_LIMIT")
    {
        stat_.exec_mode = regression_stat_t::GFD_LIMIT;
    }
    else
    {
        logger_t::erro("{} UNKNOWN exec mode {}", LOG_, exec_mode);
    }
    show_status();
}
