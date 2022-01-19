/*
 * Copyrights (c) 2014 Zhenyu Wu
 * All rights reserved.
 */
#include "regression_t.h"
#include "regression_stat_t.h"
#include "market_stat_t.h"
#include "utils.h"
#include "signal_logic.h"
#include "protobuf/subscription_t.pb.h"
#include "protobuf/order_t.pb.h"
#include "../../trade/self_trader_t.h"
#include "../../log/logger_t.h"
#include "../../signal/signal_t.h"
#include "../../signal/market_data_t.h"
#include "../../utils/strategy_parser_t.h"
#include "../../utils/symbol_parser_t.h"
#include "../../time/utils.h"
#include <cmath>
#include <algorithm>
#include <boost/lexical_cast.hpp>

using namespace ploutus::pricer::strategy;

using boost::lexical_cast;

using std::string;
using std::shared_ptr;
using std::map;
using std::max;
using std::min;
using ploutus::i::sender_i;
using ploutus::log::logger_t;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::order_result_t;
using ploutus::protobuf::subscription_result_t;
using ploutus::protobuf::unsubscription_result_t;
using ploutus::signal::market_data_t;
using ploutus::signal::signal_t;
using ploutus::pricer::strategy::is_valid;
using ploutus::pricer::strategy::get_mid_px;
using ploutus::pricer::strategy::update_cmpl_signal;
using ploutus::pricer::strategy::symbol_info_t;
using ploutus::pricer::strategy::bigsig_param_t;
using ploutus::pricer::strategy::signal_param_t;
using ploutus::pricer::strategy::take_param_t;
using ploutus::pricer::strategy::swing_param_t;
using ploutus::pricer::strategy::daily_param_t;
using ploutus::utils::strategy_parser_t;
using ploutus::utils::symbol_parser_t;
using ploutus::time::nano_to_string;

regression_t::regression_t(
        const string & strategy_name,
        shared_ptr<sender_i> trade_server,
        shared_ptr<sender_i> signal_server):
    subscriber_t(signal_server),
    order_handler_(new order_handler_t(strategy_name, trade_server, nullptr))
{
}

void regression_t::update_time_status()
{
    if (trading_hours_.is_trading_hour(exch_time_))
    {
        stat_.time_status = regression_stat_t::TRADING_HOUR;
        if (trading_hours_.is_force_close(exch_time_))
        {
            stat_.time_status = regression_stat_t::CLOSE_TIME;
        }
    }
    else
    {
        stat_.time_status = regression_stat_t::AFTER_CLOSE;
    }

    if (stat_.time_status== regression_stat_t::TRADING_HOUR)
    {
        if (stat_.trading_status==regression_stat_t::PSEUDO_TRADING &&
            exch_time_ > stat_.resume_time)
        {
            update_status(regression_stat_t::TRADING);
        }
    }
}

void regression_t::update_mkt_status()
{
    if (stat_.mkt_status==regression_stat_t::NO_MAX_MIN)
    {
        if (md_->max_price>0 && md_->min_price>0)
        {
            symbol_.max_price = md_->max_price;
            symbol_.min_price = md_->min_price;
            stat_.mkt_status = regression_stat_t::NORMAL;
            logger_t::info("{} max_price {} min_price {}",
                           LOG_, symbol_.max_price, symbol_.min_price);
        }
        else
        {
            logger_t::erro("{} HAS NO_MAX_MIN", LOG_);
            return;
        }
    }


    if (stat_.time_status==regression_stat_t::TRADING_HOUR)
    {
        if (!is_valid(md_))
        {
            logger_t::verbose("{} mkt data hit price limit",
                              LOG_);
            stat_.mkt_status = regression_stat_t::HIT_LIMIT;
            return;
        }
        double mid_price = get_mid_px(md_);
        if (mid_price > symbol_.max_price - symbol_.hard_alert
            || mid_price < symbol_.min_price + symbol_.hard_alert)
        {
            stat_.mkt_status = regression_stat_t::HARD_ALERT;
            return;
        }
        
        if (mid_price > symbol_.max_price - symbol_.soft_alert
            || mid_price < symbol_.min_price + symbol_.soft_alert)
        {
            stat_.mkt_status = regression_stat_t::SOFT_ALERT;
            return;
        }
    }

    stat_.mkt_status = regression_stat_t::NORMAL;
    return;
}

shared_ptr<regression_t> regression_t::new_strategy(
        const std::string & strategy_name,
        const std::string & tradingday,
        shared_ptr<sender_i> trade_server,
        shared_ptr<sender_i> signal_server)
{
    shared_ptr<regression_t> strategy{};

    /*
    strategy->order_handler_->set_chain(strategy);
    strategy->losswin_handler_.reset(
        new losswin_handler_t(strategy->order_handler_));
    strategy->order_handler_->set_chain(
        strategy->losswin_handler_, false);
    strategy->losswin_handler_->set_chain(strategy);
    */

    /*
     * XXX: to init
     strategy->losswin_handler_.reset(
     new losswin_handler_t(strategy->order_handler_));
     strategy->order_handler_->set_chain(
     strategy->losswin_handler_, false);
     strategy->losswin_handler_->set_chain(strategy);
     * XXX: to place order
     auto id = strategy->losswin_handler_->place_order(time, target_px, profit_px, loss_px);
     * XXX: to stop order
     strategy->losswin_handler_->stop_order(id);
    */
    string pricer_type = strategy_parser_t::get_string_param(strategy_name, "pricer_type");
    if (pricer_type.find("NEXT_TICK_TOP")!=std::string::npos
        || pricer_type == "BAR_INTERVAL"
        || pricer_type == "VOLUME_REVERSE"
        || pricer_type == "VOLUME_BAR"
        || pricer_type == "INTRADAY_VOLUME")
    {
        //auto symbol = strategy_parser_t::get_string_param(strategy_name, "trade_symbol");
        //auto contract = symbol_parser_t::get_contract(symbol);
        //auto self_trader = trade::self_trader_t::new_self_trader(contract, trade_server, signal_server);
        strategy = shared_ptr<regression_t> (
                new regression_t(strategy_name, trade_server, signal_server));
        strategy->losswin_handler_.reset(
            new losswin_handler_t(strategy->order_handler_));
        strategy->order_handler_->set_chain(
            strategy->losswin_handler_, false);
        strategy->losswin_handler_->set_chain(strategy);
    }
    else
    {
        auto strategy = shared_ptr<regression_t> (
                new regression_t(strategy_name, trade_server, signal_server));
        strategy->order_handler_->set_chain(strategy);
    }
    strategy->init(strategy_name, tradingday);
    return strategy;
}

regression_t::~regression_t()
{
}

void regression_t::recv(const msg_t & msg)
{
    if (msg.type==msg_t::ACK_SIG)
    {
        auto signal = static_cast<signal_t *>(msg.buf);
        logger_t::debug(
                "{} subscribed signal {} {}", LOG_,
                signal->name, signal->is_accept ? " successfully" : " failed");
        if (signal->is_accept)
        {
            stat_.signal_ready -= 1;
            signal->time = 0L;
            signals_.push_back(signal);
        }
        update_trading_status();
        return;
    }
    else if (msg.type==msg_t::ACK_MKT)
    {
        auto md = static_cast<market_data_t *>(msg.buf);
        if (md->is_accept)
        {
            stat_.market_ready = true;
            logger_t::info("{} subscribe market data {} successfully", LOG_, md->contract);
            md_ = md;
            md_->timestamps.exchange = 0L;
            if (stat_.use_losswin)
            {
                losswin_handler_->recv(msg);
            }
            else
            {
                order_handler_->recv(msg);
            }
            update_trading_status();
        }
        else
        {
            logger_t::erro("{} cannot subscribe market data {}", LOG_, md->contract);
        }
        return;
    }
    else if (msg.type==msg_t::PUB_MKT)
    {
        uint64_t md_time = uint64_t(md_->timestamps.exchange);
        logger_t::verbose("{} recv PUB_MKT msg "
                          "contract {} timestamp {}",
                          LOG_, md_->contract, nano_to_string(md_time));

        print_md();
        //currently TOP, BAR_INTERVAL, VOLUME_REVERSE, VOLUME_BAR, INTRADAY_VOLUME use losswin pricer
        if (stat_.use_losswin)
        {
            losswin_handler_->recv(msg);
        }
        else
        {
            order_handler_->recv(msg);
        }
        update_trading_status();
        if (exch_time_ != md_time)
        {
            exch_time_ = md_time;
            update_time_status();
        }
        update_mkt_status();

        if (stat_.pricer_type==regression_stat_t::NEXT_TICK_MR
            || stat_.pricer_type==regression_stat_t::NEXT_TICK_MR_BIG_SIG)
        {
            take_md_logic();
        }
        else if (stat_.pricer_type==regression_stat_t::SAME_TICK_PATS)
        {
            pats_md_logic();
        }
        else if (stat_.pricer_type==regression_stat_t::EARLY_NEXT_TICK_MR)
        {
            fast_md_logic();
        }
        else if (stat_.pricer_type==regression_stat_t::NEXT_TICK_SWING)
        {
            swing_md_logic();
        }
        else if (stat_.pricer_type==regression_stat_t::BAR_INTERVAL)
        {
            bar_interval_md_logic();
        }
        else if (stat_.pricer_type==regression_stat_t::VOLUME_REVERSE)
        {
            volume_reverse_md_logic();
        }
        else if (stat_.pricer_type==regression_stat_t::VOLUME_BAR)
        {
            volume_bar_md_logic();
        }
        else if (stat_.pricer_type==regression_stat_t::NEXT_TICK_TOP)
        {
            top_md_logic();
        }
        else if (stat_.pricer_type==regression_stat_t::DAILY_PLAIN)
        {
            daily_plain_md_logic();
        }
        else if (stat_.pricer_type==regression_stat_t::BAR_TOP)
        {
            bartop_md_logic();
        }
        else if (stat_.pricer_type==regression_stat_t::INTRADAY_VOLUME)
        {
            intraday_volume_md_logic();
        }
    }
    else if (msg.type==msg_t::PUB_SIG)
    {
        uint64_t md_time = uint64_t(md_->timestamps.exchange);
        logger_t::verbose("{} recv PUB_SIG msg "
                          " contract {} timestamp {} ",
                          LOG_, md_->contract, nano_to_string(md_time));
        bool updated = false;
        uint64_t lastupdate = update_signal(param_.signal_param, updated);
        if (exch_time_ != lastupdate)
        {
            exch_time_ = lastupdate;
            update_time_status();
        }
        if (stat_.use_bigsig && updated)
        {
            update_bigsig(param_.bigsig_param, param_.signal_param.cmpl_signal);
        }
        if (stat_.pricer_type==regression_stat_t::EARLY_NEXT_TICK_MR)
        {
            fast_signal_logic();
        }
    }
    else if (msg.type==msg_t::ORD_STS)
    {
        auto result = *static_cast<const order_result_t *>(msg.buf);
        auto filled_volume = result.filled_volume();
        auto filled_px = result.avg_filled_px();

        if (result.done())
        {
            if (stat_.pricer_type==regression_stat_t::NEXT_TICK_MR ||
                stat_.pricer_type==regression_stat_t::NEXT_TICK_MR_BIG_SIG)
            {
                take_result_logic(filled_volume, filled_px);
            }
            else if (stat_.pricer_type==regression_stat_t::SAME_TICK_PATS)
            {
                pats_result_logic(filled_volume, filled_px);
            }
            else if (stat_.pricer_type==regression_stat_t::EARLY_NEXT_TICK_MR)
            {
                fast_result_logic(filled_volume, filled_px);
            }
            else if (stat_.pricer_type==regression_stat_t::NEXT_TICK_SWING)
            {
                swing_result_logic(filled_volume, filled_px);
            }
            else if (stat_.pricer_type == regression_stat_t::BAR_INTERVAL)
            {
                bar_interval_result_logic(filled_volume, filled_px);
            }
            else if (stat_.pricer_type==regression_stat_t::VOLUME_REVERSE)
            {
                volume_reverse_result_logic(filled_volume, filled_px);
            }
            else if (stat_.pricer_type==regression_stat_t::VOLUME_BAR)
            {
                volume_bar_result_logic(filled_volume, filled_px);
            }
            else if (stat_.pricer_type==regression_stat_t::NEXT_TICK_TOP)
            {
                top_result_logic(filled_volume, filled_px);
            }
            else if (stat_.pricer_type==regression_stat_t::SAME_TICK_TAKER)
            {

            }
            else if (stat_.pricer_type==regression_stat_t::DAILY_PLAIN)
            {
                daily_plain_result_logic(filled_volume, filled_px);
            }
            else if (stat_.pricer_type==regression_stat_t::INTRADAY_VOLUME)
            {
                intraday_volume_result_logic(filled_volume, filled_px);
            }
        }
    }
    else if (msg.type==msg_t::AKU_MKT)
    {
        logger_t::info("{} [unsubscribe market data]", LOG_);
    }
    else if (msg.type==msg_t::AKU_SIG)
    {
        logger_t::info("{} [unsubscribe signals]", LOG_);
    }
    else
    {
        logger_t::erro("{} unexpected msg type", LOG_);
        return;
    }
}

bool regression_t::update_status(int status)
{
    if (stat_.trading_status==status)
    {
        return true;
    }
    //INIT->READY
    if (stat_.trading_status==regression_stat_t::INIT)
    {
        if (status==regression_stat_t::READY && is_ready())
        {
            stat_.trading_status = regression_stat_t::READY;
            logger_t::info("{} status:INIT->READY", LOG_);
            return true;
        }
    }
    //READY->TRADING
    if (stat_.trading_status==regression_stat_t::READY)
    {
        if (status==regression_stat_t::TRADING)
        {
            stat_.trading_status = regression_stat_t::TRADING;
            logger_t::info("{} status:READY->TRADING", LOG_);
            return true;
        }
    }
    //TRADING->STOPPED(max loss, stop())
    //TRADING->PSEUDO_TRADING(unrealized max loss)
    //TRADING->INIT(reset())
    if (stat_.trading_status==regression_stat_t::TRADING)
    {
        if (status==regression_stat_t::STOPPED)
        {
            stat_.trading_status = regression_stat_t::STOPPED;
            logger_t::info("{} status:TRADING->STOPPED", LOG_);
            return true;
        }
        else if (status==regression_stat_t::PSEUDO_TRADING) {
            stat_.trading_status = regression_stat_t::PSEUDO_TRADING;
            stat_.resume_time = exch_time_ + stat_.freeze_seconds * 1000000000;
            logger_t::info("{} status:TRADING->PSEUDO_TRADING. Resume at timesstamp {}",
                           LOG_,
                           nano_to_string(stat_.resume_time));
            return true;
        }
        else if (status==regression_stat_t::INIT) {
            stat_.trading_status = regression_stat_t::INIT;
            stat_.is_start = false;
            logger_t::info("{} status:TRADING->INIT reset is_start_ {} ",
                           LOG_, stat_.is_start);
            return true;
        }
    }
    //PSEUDO_TRADING->TRADING(resume time)
    //PSEUDO_TRADING->STOPPED(max loss, stop())
    //PSEUDO_TRADING->INIT(reset())
    if (stat_.trading_status==regression_stat_t::PSEUDO_TRADING)
    {
        if (status==regression_stat_t::TRADING)
        {
            stat_.resume_time = 0;
            stat_.trading_status = regression_stat_t::TRADING;
            logger_t::info("{} status:PSEUDO_TRADING->TRADING/reset resume time", LOG_);
            return true;
        }
        else if(status==regression_stat_t::STOPPED)
        {
            stat_.trading_status = regression_stat_t::STOPPED;
            logger_t::info("{} status:PSEUDO_TRADING->STOPPED", LOG_);
            return true;
        }
        else if(status==regression_stat_t::INIT) {
            stat_.trading_status = regression_stat_t::INIT;
            stat_.is_start = false;
            logger_t::info("{} status:PSEUDO_TRADING->INIT reset is_start_ {}",
                           LOG_, stat_.is_start);
            return true;
        }
    }
    //STOPPED->INIT(reset())
    if (stat_.trading_status==regression_stat_t::STOPPED)
    {
        if (status==regression_stat_t::INIT)
        {
            stat_.trading_status = regression_stat_t::INIT;
            stat_.is_start = false;
            logger_t::info("{} status:STOPPED->INIT reset is_start_ {} ",
                           LOG_, stat_.is_start);
            return true;
        }
    }
    logger_t::warn("{} status:cannot switch from {} to {}",
                   LOG_, int(stat_.trading_status), int(status));
    return false;
}

void regression_t::update_trading_status()
{
    if (stat_.trading_status==regression_stat_t::INIT)
    {
        if (is_ready())
        {
            update_status(regression_stat_t::READY);
            if (stat_.is_start)
            {
                update_status(regression_stat_t::TRADING);
            }
        }
        return;
    }
    else if (stat_.trading_status==regression_stat_t::READY)
    {
        if (stat_.is_start)
        {
            update_status(regression_stat_t::TRADING);
        }
        return;
    }

    if (stat_.trading_status==regression_stat_t::STOPPED)
    {
        return;
    }
    else if (stat_.trading_status==regression_stat_t::PSEUDO_TRADING)
    {
        if (exch_time_ > stat_.resume_time)
        {
            update_status(regression_stat_t::TRADING);
        }
        return;
    }
    else if (stat_.trading_status==regression_stat_t::TRADING)
    {

        bool max_loss = false;
        bool unrealized_max_loss = false;
        auto position = order_handler_->get_position();

        max_loss = (position.get_total_theo_pnl() <= -risk_.max_loss);
        unrealized_max_loss = (position.theo_u_pnl < -risk_.unrealized_max_loss);

        if (max_loss)
        {
            // hit max loss, stop!
            logger_t::warn("{} HIT MAX_LOSS! STOPPED at timestamp {}",
                           LOG_, nano_to_string(exch_time_));
            update_status(regression_stat_t::STOPPED);
            if (position.theo_position==0
                && position.current_position!=0)
            {
                close_all_position();
            }
        }
        else if (unrealized_max_loss)
        {
            //hit unrealized max loss, pause!!!
            logger_t::warn("{} HIT UNREALIZED_MAX_LOSS! at timestamp {}",
                           LOG_, nano_to_string(exch_time_));
            update_status(regression_stat_t::PSEUDO_TRADING);
            if (position.theo_position==0
                && position.current_position!=0)
            {
                close_all_position();
            }
        }
        return;
    }
}

void regression_t::close_all_position()
{
    std::unique_lock<std::recursive_mutex> lock(m_);
    auto position = order_handler_->get_position();
    if (position.theo_position != 0 || position.current_position ==0)
    {
        return;
    }

    logger_t::info("{} [calc_order] signal_val {} orderNum {} ",
                   LOG_, NAN, order_handler_->get_order_number());
    if (stat_.use_bigsig)
    {
        logger_t::info("{} [bigsig] bigsig_value {} bigsig_time {}",
                       LOG_, param_.bigsig_param.bigsig.bigsig_value,
                       nano_to_string(param_.bigsig_param.bigsig.bigsig_time));
    }
    logger_t::warn("{} [close_all_pos] mkt_time {} pos {}->{} px {}/{}",
                   LOG_, nano_to_string(exch_time_), position.current_position, 0,
                   md_->bid[0].price, md_->ask[0].price);

    order_handler_->smart_market_order(exch_time_, -position.current_position);
}

uint64_t regression_t::update_signal(signal_param_t & signal_param, bool & updated)
{
    signal_stat_t & last_signal = signal_param.last_signal;
    signal_stat_t & cmpl_signal = signal_param.cmpl_signal;

    double val = 0;
    string all_signals = "";
    string updated_signals = "";

    uint64_t last = 0L;
    uint64_t md_time = md_->timestamps.exchange;
    uint64_t last_local = 0L;
    uint64_t local_time = md_->timestamps.dataserver;
    for (auto & it : signals_)
    {
        if (it->time > last)
        {
            last = it->time;
            updated_signals = "";
        }
        if (it->local_time > last_local)
        {
            last_local = it->local_time;
        }
        if (it->time == last)
        {
            updated_signals += (updated_signals==""?"":", ") + it->name + ": "
                + lexical_cast<string>(double(it->value));
        }
        val += sig2coeff_[it->name]*double(it->value);
        all_signals += (all_signals==""?"":", ") + it->name + ": "
            + lexical_cast<string>(sig2coeff_[it->name]*double(it->value));
    }
    logger_t::verbose(
            "{} [received_signal] md_time {} local_time {} "
            "signal_lastupdate {} last_local {} "
            "signals: {{{}}} [signals] signal_val {} {{{}}}",
            LOG_, nano_to_string(md_time), nano_to_string(last_local),
            nano_to_string(last), nano_to_string(last_local),
            updated_signals, val, all_signals);
    updated = update_cmpl_signal(last, last_local, last_signal, cmpl_signal, signal_param.use_exch_time, LOG_);

    if (signal_param.use_exch_time)
    {
        if (last > last_signal.lastupdate)
        {
            copy_signal(last_signal, cmpl_signal, LOG_);
            updated = true;
        }
    }
    else
    {
        if (last_local > last_signal.local_time + 350000000)
        {
            copy_signal(last_signal, cmpl_signal, LOG_);
            updated = true;
        }
    }

    last_signal.lastupdate = last;
    last_signal.md_time = md_->timestamps.exchange;
    last_signal.local_time = last_local;
    last_signal.mid_px = get_mid_px(md_);
    last_signal.signal_value = (signal_param.is_delta_model ? val :
                                ((exp(val/1000.0)-1)*last_signal.mid_px) / symbol_.ticksize);
    last_signal.raw_value = val;

    logger_t::verbose("{} [last_signal] lastupdate{} md_time {} local_time {}"
                      "signal_val {} raw_val {} mid_px {}",
                      LOG_, nano_to_string(last_signal.lastupdate),
                      nano_to_string(last_signal.md_time),
                      nano_to_string(last_signal.local_time),
                      last_signal.signal_value, last_signal.raw_value, last_signal.mid_px);
    return last_signal.lastupdate;
}

void regression_t::update_bigsig(bigsig_param_t & param, const signal_stat_t & signal)
{
    double signal_value = (std::isnan(signal.signal_value) ? 0.0 : signal.signal_value);
    if (!param.is_ready && !param.is_fixed_thr)
    {
        //find threshold for bigsig_param
        sample_signals_.push_back(signal_value);
        if (sample_signals_.size()==param.sample_size)
        {
            std::sort(sample_signals_.begin(), sample_signals_.end());
            param.pos_thr = param.pos_mult * std::abs(sample_signals_.at(param.sample_size-1));
            param.neg_thr = param.neg_mult * std::abs(sample_signals_.at(0));

            logger_t::erro("{} [bigsig] signal_lastupdate {} md_time {} "
                           "bigsig_pos {} bigsig_neg {} "
                           "pos_raw {} pos_mult {} neg_raw {} neg_mult {} px_last {}",
                           LOG_, nano_to_string(signal.lastupdate), nano_to_string(signal.md_time),
                           param.pos_thr, param.neg_thr,
                           sample_signals_.at(param.sample_size-1), param.pos_mult,
                           sample_signals_.at(0), param.neg_mult, signal.mid_px);
            param.is_ready = true;
        }
    }

    if (!param.is_ready)
    {
        return;
    }

    bigsig_stat_t & bigsig = param.bigsig;
    if (signal_value > param.pos_thr ||
        signal_value <-param.neg_thr)
    {
        bigsig.valid = (param.valid_check==0 ? true
                        :(signal_value * bigsig.bigsig_value > 0
                          && signal.lastupdate<bigsig.bigsig_time+param.valid_check*1000000000));
        logger_t::info("{} [bigsig_update] valid_check {} "
                       "signal_value {} signal_lastupdate {} "
                       "bigsig_value {} bigsig_time {} bigsig_valid {}",
                       LOG_, param.valid_check,
                       signal_value, nano_to_string(signal.lastupdate),
                       bigsig.bigsig_value, nano_to_string(bigsig.bigsig_time), bigsig.valid);
        bigsig.bigsig_value = signal_value;
        bigsig.md_time = signal.md_time;
        bigsig.bigsig_time = signal.lastupdate;
        bigsig.bigsig_px = signal.mid_px;
    }
}

bool regression_t::is_ready()
{
    return (stat_.market_ready
            && stat_.signal_ready == 0);
}

void regression_t::show_status()
{

    logger_t::console(
        "{} [regression_stat] strategy_name {} tradingday {} "
        "exec_mode {} size {} pricer_type {} "
        "trading_status {} time_status {} mkt_status {} "
        "resume_time {} freeze_seconds {} flat_seconds {} "
        "market_ready {} signal_ready {} is_start {} "
        "use_signal {} use_bigsig {}",
        LOG_, stat_.strategy_name, stat_.tradingday,
        stat_.exec_mode, stat_.size, stat_.pricer_type,
        stat_.trading_status, stat_.time_status, stat_.mkt_status,
        stat_.resume_time, stat_.freeze_seconds, stat_.flat_seconds,
        stat_.market_ready, stat_.signal_ready, stat_.is_start,
        stat_.use_signal, stat_.use_bigsig);
    show_symbol();
    show_param();
    show_risk();
}

void regression_t::show_symbol()
{
    logger_t::console(
        "{} [symbol_info] symbol {} contract {} "
        "max_price {} min_price {} ticksize {} multiplier {} "
        "soft_alert {} hard_alert {} max_min_ready {} ",
        LOG_, symbol_.symbol, symbol_.contract,
        symbol_.max_price, symbol_.min_price, symbol_.ticksize, symbol_.multiplier,
        symbol_.soft_alert, symbol_.hard_alert, symbol_.max_min_ready);
}

void regression_t::show_position()
{
    order_handler_->log();
}

void regression_t::show_pnl()
{
    if (stat_.use_losswin && losswin_order_id_.size()>0)
    {
        losswin_handler_->log_summary(losswin_order_id_);
    }
}

void regression_t::show_risk()
{
    logger_t::info(
        "{} [risk] max_loss {} unrealized_max_loss {}",
        LOG_, risk_.max_loss, risk_.unrealized_max_loss);
}

void regression_t::print_bigsig_param(const bigsig_param_t & param)
{
    logger_t::info(
        "{} [bigsig_param] is_fixed_thr {} pos_thr {} neg_thr {} "
        "pos_mult {} neg_mult {} valid_check {}",
        LOG_, param.is_fixed_thr,
        param.pos_thr, param.neg_thr, param.pos_mult, param.neg_mult,
        param.valid_check);
}

void regression_t::print_signal_param(const signal_param_t & param)
{
    logger_t::info(
        "{} [signal_param] is_delta_model {} last_signal {} cmpl_signal {}",
        LOG_, param.is_delta_model,
        param.last_signal.signal_value,
        param.cmpl_signal.signal_value);
}

void regression_t::print_param(const daily_param_t & param)
{
    logger_t::info(
        "{} [daily_param] ma5 {} mr_ratio {} ma_ratio {} "
        "volume_prev1 {} volume_prev2 {} volume_ratio {} "
        "take {} low_take {} capital {} stop_loss {} "
        "px_enter {} score {} position {} fund_bias {} done {}",
        LOG_, param.ma5, param.mr_ratio, param.ma_ratio,
        param.volume_prev1, param.volume_prev2, param.volume_ratio,
        param.take, param.low_take, param.capital, param.stop_loss,
        param.px_enter, param.score, param.pos, param.fund_bias, param.done);
}

void regression_t::print_param(const take_param_t & param)
{
    logger_t::info(
        "{} [take_param] take {} low_take {}",
        LOG_, param.take, param.low_take);
}

void regression_t::print_param(const swing_param_t & param)
{
    logger_t::info(
        "{} [swing_param] stop_loss {} take_profit {}",
        LOG_, param.stop_loss, param.take_profit);
}

void regression_t::print_param(const bar_interval_param_t & param)
{
    logger_t::info(
        "{} [bar_interval_param] take {} standardized {} "
        "adjust {} {} {} {} {} "
        "stop_loss {} take_profit {} "
        "top_size {} checkpoints {} {} {} {} {} {} {} {} {} {} "
        "pos_thresh {} neg_thresh {}",
        LOG_, param.take, param.standardized,
        param.adjust[0], param.adjust[1],
        param.adjust[2], param.adjust[3], param.adjust[4],
        param.stop_loss, param.take_profit,
        param.top_size,
        nano_to_string(param.checkpoints[0]),
        nano_to_string(param.checkpoints[1]),
        nano_to_string(param.checkpoints[2]),
        nano_to_string(param.checkpoints[3]),
        nano_to_string(param.checkpoints[4]),
        nano_to_string(param.checkpoints[5]),
        nano_to_string(param.checkpoints[6]),
        nano_to_string(param.checkpoints[7]),
        nano_to_string(param.checkpoints[8]),
        nano_to_string(param.checkpoints[9]),
        param.pos_thresh, param.neg_thresh);
}

void regression_t::print_param(const volume_reverse_param_t & param)
{
    logger_t::info(
        "{} [volume_reverse_param] mean_take {} px_take {} std_take {} "
        "adjust {} {} {} {} {} "
        "stop_loss {} take_profit {} "
        "checkpoints {} {} {} {} {} {} {} {} {} {} "
        "base_volume_time {} volume_thresh {} trade_logic {}",
        LOG_, param.mean_take, param.px_take, param.std_take,
        param.adjust[0], param.adjust[1],
        param.adjust[2], param.adjust[3], param.adjust[4],
        param.stop_loss, param.take_profit,
        nano_to_string(param.checkpoints[0]),
        nano_to_string(param.checkpoints[1]),
        nano_to_string(param.checkpoints[2]),
        nano_to_string(param.checkpoints[3]),
        nano_to_string(param.checkpoints[4]),
        nano_to_string(param.checkpoints[5]),
        nano_to_string(param.checkpoints[6]),
        nano_to_string(param.checkpoints[7]),
        nano_to_string(param.checkpoints[8]),
        nano_to_string(param.checkpoints[9]),
        nano_to_string(param.base_volume_time),
        param.volume_thresh, param.trade_logic);
}

void regression_t::print_param(const volume_bar_param_t & param)
{
    logger_t::info(
        "{} [volume_bar_param] mean_take {} px_take {} "
        "top_take {} topstd_take {} "
        "adjust {} {} {} {} {} "
        "stop_loss {} take_profit {} max_trades {} "
        "night_volume {} volume_thresh {} trade_logic {}",
        LOG_, param.mean_take, param.px_take,
        param.top_take, param.topstd_take,
        param.adjust[0], param.adjust[1],
        param.adjust[2], param.adjust[3], param.adjust[4],
        param.stop_loss, param.take_profit, param.max_trades,
        param.night_volume, param.volume_thresh, param.trade_logic);
}

void regression_t::print_param(const top_param_t & param)
{
    logger_t::info(
        "{} [top_param] take {} trade_logic {} px_move {} "
        "adjust {} {} {} {} {} "
        "stop_loss {} take_profit {} "
        "top_size {} sample_stime {} sample_etime {} flat_time {} "
        "pos_thresh {} neg_thresh {} "
        "volume_reverse_ratio {} "
        "check_points_flatten {} {} {} {} {}",
        LOG_, param.take, param.trade_logic, param.px_move,
        param.adjust[0], param.adjust[1],
        param.adjust[2], param.adjust[3], param.adjust[4],
        param.stop_loss, param.take_profit,
        param.top_size,
        nano_to_string(param.sample_stime),
        nano_to_string(param.sample_etime),
        nano_to_string(param.flat_time),
        param.pos_thresh, param.neg_thresh,
        param.volume_reverse_ratio,
        nano_to_string(param.check_points_flatten[0]),
        nano_to_string(param.check_points_flatten[1]),
        nano_to_string(param.check_points_flatten[2]),
        nano_to_string(param.check_points_flatten[3]),
        nano_to_string(param.check_points_flatten[4]));
}

void regression_t::print_param(const bartop_param_t & param, uint64_t barsize)
{
    logger_t::info(
        "{}[bartop_param] barsize {} take {} "
        "stop_loss {} take_profit {} top_size {}",
        LOG_, barsize, param.take,
        param.stop_loss, param.take_profit, param.top_size);
}

void regression_t::print_param(const intraday_volume_param_t & param)
{
    logger_t::info(
        "{}[intraday_volume_param] "
        "open_volume_time {} open_volume {} "
        "base_volume_time {} base_volume {} "
        "stop_loss {} {} {} {} {} "
        "take_profit {} {} {} {} {} "
        "size {} {} {} {} {} "
        "check_points {} {} {} {} {} "
        "volume_thresh {} {} {} {} {} "
        "terminate {}",
        LOG_,
        nano_to_string(param.open_volume_time), param.open_volume,
        nano_to_string(param.base_volume_time), param.base_volume,
        param.stop_loss[0],
        param.stop_loss[1],
        param.stop_loss[2],
        param.stop_loss[3],
        param.stop_loss[4],
        param.take_profit[0],
        param.take_profit[1],
        param.take_profit[2],
        param.take_profit[3],
        param.take_profit[4],
        param.size[0],
        param.size[1],
        param.size[2],
        param.size[3],
        param.size[4],
        nano_to_string(param.check_points[0]),
        nano_to_string(param.check_points[1]),
        nano_to_string(param.check_points[2]),
        nano_to_string(param.check_points[3]),
        nano_to_string(param.check_points[4]),
        param.volume_thresh[0],
        param.volume_thresh[1],
        param.volume_thresh[2],
        param.volume_thresh[3],
        param.volume_thresh[4],
        param.terminate);
}

void regression_t::show_param()
{
    if (param_.type==param_t::TAKE)
    {
        print_param(param_.data.take);
        print_signal_param(param_.signal_param);
        print_bigsig_param(param_.bigsig_param);
    }
    else if (param_.type==param_t::SWING)
    {
        print_param(param_.data.swing);
        print_signal_param(param_.signal_param);
        print_bigsig_param(param_.bigsig_param);
    }
    else if (param_.type==param_t::BAR_INTERVAL)
    {
        print_param(param_.data.bar_interval);
        print_signal_param(param_.signal_param);
    }
    else if (param_.type==param_t::VOLUME_REVERSE)
    {
        print_param(param_.data.volume_reverse);
        print_signal_param(param_.signal_param);
    }
    else if (param_.type==param_t::VOLUME_BAR)
    {
        print_param(param_.data.volume_bar);
        print_signal_param(param_.signal_param);
    }
    else if (param_.type==param_t::TOP)
    {
        print_param(param_.data.top);
        print_signal_param(param_.signal_param);
    }
    else if (param_.type==param_t::DAILY)
    {
        print_param(param_.data.daily);
    }
    else if (param_.type==param_t::BARTOP)
    {
        print_param(param_.data.bartop, param_.bar_size);
    }
    else if (param_.type==param_t::INTRADAY_VOLUME)
    {
        print_param(param_.data.intraday_volume);
    }
}

void regression_t::start()
{
    stat_.is_start = true;
    if (stat_.trading_status==regression_stat_t::READY)
    {
        update_status(regression_stat_t::TRADING);
    }
    logger_t::warn("{} strategy start. status {}",
                   LOG_, stat_.trading_status);
}

void regression_t::freeze()
{
    logger_t::console("{} FREEZE by user", LOG_);
    update_status(regression_stat_t::PSEUDO_TRADING);
}

void regression_t::unfreeze()
{
    update_status(regression_stat_t::TRADING);
    logger_t::console("{} UNFREEZE strategy", LOG_);
}

void regression_t::stop()
{
    update_status(regression_stat_t::STOPPED);
    if (stat_.pricer_type!=regression_stat_t::NEXT_TICK_TOP
        || stat_.pricer_type == regression_stat_t::BAR_INTERVAL)
    {
        order_handler_->cancel_all_orders();
        close_all_position();
    }
    logger_t::console("{} STOP strategy", LOG_);
}

void regression_t::kill()
{
    update_status(regression_stat_t::STOPPED);
    close_all_position();
    logger_t::console("{} KILL strategy)", LOG_);
}

void regression_t::set_max_loss(double max_loss)
{
    logger_t::console(
        "{} [set max_loss]: {} -> {}",
        LOG_, risk_.max_loss, max_loss);
    risk_.max_loss = max_loss;
}

void regression_t::set_trade_size(int trade_size)
{
    logger_t::console(
        "{} [set trade_size]: {} -> {}",
        LOG_, stat_.size, trade_size);
    stat_.size = trade_size;
}

double regression_t::get_pnl()
{
    return order_handler_->get_position().get_total_pnl();
}

uint64_t regression_t::get_lastupdate()
{
    return exch_time_;
}

string regression_t::get_trade_contract()
{
    return symbol_.contract;
}

bool regression_t::is_stop()
{
    return (stat_.trading_status==regression_stat_t::STOPPED);
}

void regression_t::print_md()
{
    logger_t::info(
        "{} [marketdata] contract {} timestamp {} "
        "open {} high {} low {} last {} "
        "volume {} bid {}@{} ask {}@{}",
        LOG_, md_->contract, nano_to_string(uint64_t(md_->timestamps.exchange)),
        double(md_->open_price), double(md_->highest_price), double(md_->lowest_price), double(md_->lastprice),
        md_->volume, md_->bid[0].volume, double(md_->bid[0].price), md_->ask[0].volume, double(md_->ask[0].price));
}

void regression_t::print_signal(const signal_param_t & param)
{
    logger_t::info(
        "{} [signal] last_lastupdate {} last_value {} "
        "cmpl_lastupdate {} cmpl_val {} ",
        LOG_,
        nano_to_string(param.last_signal.lastupdate),
        param.last_signal.signal_value,
        nano_to_string(param.cmpl_signal.lastupdate),
        param.cmpl_signal.signal_value);
}

void regression_t::print_bigsig(const bigsig_stat_t & bigsig)
{
    logger_t::info("{} [bigsig] bigsig_time {} bigsig_value {} bigsig_px {}",
                   LOG_, nano_to_string(bigsig.bigsig_time),
                   bigsig.bigsig_value, bigsig.bigsig_px);

}

double regression_t::get_slippage()
{
    return order_handler_->get_position().avg_slippage;
}

uint64_t regression_t::get_count()
{
    return stat_.count;
}

double regression_t::get_pos_signal()
{
    if (stat_.pricer_type==regression_stat_t::NEXT_TICK_TOP)
    {
        return param_.data.top.pos_signal;
    }
    else if (stat_.pricer_type==regression_stat_t::VOLUME_REVERSE)
    {
        return param_.data.volume_reverse.pos_signal;
    }
    else if (stat_.pricer_type==regression_stat_t::VOLUME_BAR)
    {
        return param_.data.volume_bar.pos_signal;
    }
    return NAN;
}

double regression_t::get_neg_signal()
{
    if (stat_.pricer_type==regression_stat_t::NEXT_TICK_TOP)
    {
        return param_.data.top.neg_signal;
    }
    else if (stat_.pricer_type==regression_stat_t::VOLUME_REVERSE)
    {
        return param_.data.volume_reverse.neg_signal;
    }
    else if (stat_.pricer_type==regression_stat_t::VOLUME_BAR)
    {
        return param_.data.volume_bar.neg_signal;
    }
    return NAN;
}
