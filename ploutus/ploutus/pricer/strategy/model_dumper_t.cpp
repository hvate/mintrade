/*
 * Copyright 2017 YanYun Tech Co., Ltd. 
 * All rights reserved. 
 * @author Ping Xu
 */

#include "model_dumper_t.h"
#include "utils.h"
#include "../../time/utils.h"
#include "protobuf/signal_t.pb.h"
#include "protobuf/market_data_t.pb.h"
#include "protobuf/signal_update_t.pb.h"
#include "../../log/logger_t.h"
#include "../../utils/strategy_parser_t.h"
#include "../../utils/signal_parser_t.h"
#include "../../utils/symbol_parser_t.h"
#include <boost/filesystem.hpp>
#include <boost/lexical_cast.hpp>

using namespace ploutus::pricer::strategy;
using boost::lexical_cast;
using std::string;
using std::map;
using std::shared_ptr;
using ploutus::signal::signal_t;
using ploutus::signal::market_data_t;
using ploutus::log::logger_t;
using ploutus::utils::strategy_parser_t;
using ploutus::utils::signal_parser_t;
using ploutus::utils::symbol_parser_t;
using ploutus::i::sender_i;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::storage_t;
using ploutus::protobuf::signal_update_t;
using boost::filesystem::path;
using ploutus::time::clock_range_t;
using ploutus::pricer::strategy::get_mid_px;
using ploutus::pricer::strategy::get_weighted_px;
using ploutus::time::nano_to_string;

model_dumper_t::model_dumper_t(
    shared_ptr<sender_i> signal_server,
    const string & output_filename):
    subscriber_t(signal_server)
{
    path output_filepath(output_filename);
    storage_ = shared_ptr<storage_t>(new storage_t(output_filepath));
    clock_range_ = clock_range_t("09:00:00", "15:00:00");
}

shared_ptr<model_dumper_t> model_dumper_t::new_model_dumper(
    shared_ptr<sender_i> signal_server,
    const string & output_filename)
{
    auto dumper = shared_ptr<model_dumper_t>(
        new model_dumper_t(signal_server, output_filename));
    return dumper;
}

model_dumper_t::~model_dumper_t()
{
}

void model_dumper_t::run()
{
    std::vector<string> models = strategy_parser_t::get_all_strategy();
    logger_t::info("find {} models", models.size());
    std::map<string, double> signals;
    string symbol;
    
    std::map<string, bool> subscribed;
    for(auto model : models)
    {
        signals = strategy_parser_t::get_map_param(model, "signals");
        symbol = strategy_parser_t::get_string_param(model, "symbol");
        if (strategy_parser_t::has_param(model, "model_type"))
        {
            model2type_[model] = ((strategy_parser_t::get_string_param(model, "model_type"))=="return");
        }
        else
        {
            logger_t::erro("model {} has NO model type", model);
            model2type_[model] = false;
        }
        //lastupdate md_time local_time signal_value raw_value mid_px
        last_signals_[model] = {0L, 0L, 0L, NAN, NAN, NAN};
        cmpl_signals_[model] = {0L, 0L, 0L, NAN, NAN, NAN};
        model2ticksize_[model] = symbol_parser_t::get_ticksize(symbol);
        model2contract_[model] = symbol_parser_t::get_contract(symbol);
    }
    for (auto model : models)
    {
        signals = strategy_parser_t::get_map_param(model, "signals");
        symbol = strategy_parser_t::get_string_param(model, "symbol");
        for (auto signal : signals)
        {
            logger_t::info("model {} signal {} coeff {}",
                           model, signal.first, signal.second);
            model2signals_[model].push_back(signal.first);
            coeffmap_[model][signal.first] = signal.second;
            
            logger_t::info("subscribe signal {}", signal.first);
            if (subscribed.find(signal.first)==subscribed.end())
            {
                subscribe_signal(signal.first, shared_from_this());
                subscribed[signal.first] = true;
            }
        }
        logger_t::info("subscribe symbol {} ", symbol);
        if (subscribed.find(symbol)==subscribed.end())
        {
            subscribe_symbol(symbol, shared_from_this());
            subscribed[symbol] = true;
        }
        logger_t::warn("model {} has {} signals symbol {} contract {} ticksize {}",
                       model, signals.size(), symbol,
                       model2contract_[model],
                       model2ticksize_[model]);
    }
    logger_t::warn("model dumper find {} models and subscribed {} signals and symbols",
                   models.size(), subscribed.size());
}

void model_dumper_t::recv(const msg_t & msg)
{
    if (msg.type==msg_t::ACK_SIG)
    {
        auto signal = static_cast<signal_t *>(msg.buf);
        if (signal->is_accept)
        {
            signal->time = 0L;
            signals_[signal->name] = signal;
        }
        logger_t::info(
            "subscribed signal {} {} total {}",
            signal->name, signal->is_accept ? " successfully" : " failed", signals_.size());
        
        return;
    }
    else if (msg.type==msg_t::ACK_MKT)
    {
        auto md = static_cast<market_data_t *>(msg.buf);
        if (md->is_accept)
        {
            md->timestamps.exchange = 0L;
            for (auto & it : model2contract_)
            {
                if (md->contract==it.second)
                {
                    mds_[it.first] = md;
                    logger_t::info("model {} subscribed mkt contract {}",
                                   it.first, it.second);
                }
            }
        }
        else
        {
            logger_t::erro("cannot subscribe market data {}", md->contract);
        }
        return;
    }
    else if (msg.type==msg_t::PUB_SIG)
    {
        //std::cout << "recv PUB_SIG msg\n";
        for (auto & it : model2signals_)
        {
            update_signals(it.first);
        }
    }
    else if (msg.type==msg_t::PUB_MKT)
    {
        //std::cout << "recv PUB_MKT msg\n";
        for (auto & it : model2signals_)
        {
            update_md(it.first);
        }
    }
    else
    {
        logger_t::erro("unexpected msg type");
        return;
    }
}

void model_dumper_t::update_signals(const string & model)
{
    double val = 0;
    string all_signals = "";
    string updated_signals = "";

    uint64_t last = 0L;
    ploutus::signal::signal_t * signal;
    std::map<std::string, double> coeff = coeffmap_[model];
    ploutus::signal::market_data_t * md = mds_[model];

    for (auto & it : model2signals_[model])
    {
        if (signals_[it]->time > last)
        {
            last = signals_[it]->time;
            updated_signals = "";
        }
        if (signals_[it]->time == last)
        {
            updated_signals += (updated_signals==""?"":", ") + signals_[it]->name + ": "
                + lexical_cast<string>(double(signals_[it]->value));
        }
        val += coeff[signals_[it]->name] * double(signals_[it]->value);
        all_signals += (all_signals==""?"":", ") + signals_[it]->name + ": "
            + lexical_cast<string>(coeff[signals_[it]->name]*double(signals_[it]->value));
    }
    logger_t::verbose(
        "model {} [received_signal]"
        "timestamp_market: {} "
        "timestamp_signal: {} "
        "signals: {{{}}} "
        "[signals]: signal_val: {} "
        "{{{}}}",
        model,
        nano_to_string(uint64_t(md->timestamps.exchange)),
        last,
        updated_signals,
        val,
        all_signals);
    if (last > last_signals_[model].lastupdate)
    {
        copy_signal(last_signals_[model], cmpl_signals_[model]);
    }
    last_signals_[model].lastupdate = last;
    last_signals_[model].md_time = uint64_t(md->timestamps.exchange);
    last_signals_[model].mid_px = get_mid_px(md);
    if (model2type_[model])
    {
        last_signals_[model].signal_value = ((exp(val/1000.0)-1)*last_signals_[model].mid_px) / model2ticksize_[model];
    }
    else
    {
        last_signals_[model].signal_value = val;
    }
    last_signals_[model].raw_value = val;
    logger_t::verbose(
        "model {} [last_signal] "
        "timestamp: {} "
        "signal_val: {} "
        "raw_val: {} "
        "px_time: {} "
        "mid_px: {} ",
        model,
        nano_to_string(last_signals_[model].lastupdate),
        last_signals_[model].signal_value,
        last_signals_[model].raw_value,
        nano_to_string(last_signals_[model].md_time),
        last_signals_[model].mid_px);
}

void model_dumper_t::copy_signal(signal_stat_t & from, signal_stat_t & to)
{
    logger_t::verbose("[cmpl_signal] "
                      "time {}->{} val {}->{} mid_px {}->{}",
                      nano_to_string(to.lastupdate),
                      nano_to_string(from.lastupdate),
                      to.signal_value,
                      from.signal_value,
                      to.mid_px,
                      from.mid_px);
    
    to.lastupdate = from.lastupdate;
    to.signal_value = from.signal_value;
    to.raw_value = from.raw_value;
    to.md_time = from.md_time;
    to.mid_px = from.mid_px;
}

void model_dumper_t::update_md(const std::string & model)
{
    ploutus::signal::market_data_t * md = mds_[model];
    uint64_t timestamp = mds_[model]->timestamps.exchange;
    if (timestamp > last_signals_[model].lastupdate)
    {
        logger_t::verbose("[mkt_data] copy_signal here");
        copy_signal(last_signals_[model], cmpl_signals_[model]);
    }
    logger_t::verbose("[mkt_data] write signals here");
    signal_update_t update;
    update.set_model(model);
    update.set_contract(model2contract_[model]);
    update.set_timestamp(nano_to_string(timestamp));
    update.set_signal_value(cmpl_signals_[model].signal_value);
    update.set_lastprice(double(md->lastprice));
    logger_t::verbose("[signal_update] model {} "
                      "contract {} time {} "
                      "sig {} lastprice {}",
                      update.model(),
                      update.contract(),
                      update.timestamp(),
                      update.signal_value(),
                      update.lastprice());
    storage_->append(update);
}
