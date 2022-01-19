/*
 * Copyright 2017 YanYun Tech Co., Ltd. 
 * All rights reserved. 
 * @author Ping Xu
 */

#include "signal_dumper_t.h"
#include "protobuf/signal_t.pb.h"
#include "protobuf/market_data_t.pb.h"
#include "protobuf/market_update_t.pb.h"
#include "../../log/logger_t.h"
#include "../../utils/signal_parser_t.h"
#include "../../utils/symbol_parser_t.h"
#include "../../time/calendar_time_t.h"
#include <boost/filesystem.hpp>

using namespace ploutus::pricer::strategy;

using std::string;
using std::map;
using std::shared_ptr;
using ploutus::signal::signal_t;
using ploutus::signal::market_data_t;
using ploutus::log::logger_t;
using ploutus::time::calendar_time_t;
using ploutus::utils::signal_parser_t;
using ploutus::utils::symbol_parser_t;
using ploutus::i::sender_i;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::storage_t;
using ploutus::protobuf::market_update_t;
using boost::filesystem::path;
using ploutus::time::clock_range_t;

signal_dumper_t::signal_dumper_t(
    shared_ptr<sender_i> signal_server,
    const string & stime,
    const string & etime,
    const string & output_filename):
    subscriber_t(signal_server)
{
    path output_filepath(output_filename);
    storage_ = shared_ptr<storage_t>(new storage_t(output_filepath));
    count_ = 0;
    clock_range_ = clock_range_t(stime, etime);
}

shared_ptr<signal_dumper_t> signal_dumper_t::new_signal_dumper(
    shared_ptr<sender_i> signal_server,
    const string & stime,
    const string & etime,
    const string & output_filename)
{
    auto dumper = shared_ptr<signal_dumper_t>(
        new signal_dumper_t(signal_server, stime, etime, output_filename));
    return dumper;
}

signal_dumper_t::~signal_dumper_t()
{
}

void signal_dumper_t::connect(const string & symbol, const string & signal)
{
    string contract = symbol_parser_t::get_contract(symbol);
    if (contract2signals_.find(contract)==contract2signals_.end())
    {
        std::vector<string> related_signal;
        related_signal.push_back(signal);
        contract2signals_[contract] = related_signal;
        //logger_t::verbose("new connect {}->{}", contract, signal);
    }
    else
    {
        contract2signals_[contract].push_back(signal);
        //logger_t::verbose("add connect {}->{}", contract, signal);
    }
    
}

void signal_dumper_t::run()
{
    std::vector<string> signals = signal_parser_t::get_all_signals();
    logger_t::info("find {} signals", signals.size());
    int n_signal = 0;
    for(auto it : signals)
    {
        if (!signal_parser_t::is_valid(it))
        {
            logger_t::warn("{} is not a valid signal", it);
            continue;
        }
        connect(signal_parser_t::get_port(it), it);
        if (signal_parser_t::has_dep(it))
        {
            connect(signal_parser_t::get_dep(it), it);
        }
        
        logger_t::info("subscribe signal {} ", it);
        subscribe_signal(it, shared_from_this());
        n_signal++;

        logger_t::info("subscribe symbol {} ", signal_parser_t::get_port(it));
        subscribe_symbol(signal_parser_t::get_port(it), shared_from_this());
        if (signal_parser_t::has_dep(it))
        {
            logger_t::info("subscribe symbol {} ", signal_parser_t::get_dep(it));
            subscribe_symbol(signal_parser_t::get_dep(it), shared_from_this());
        }
    }
    logger_t::info("subscribe {} signals and {} symbols",
                   n_signal, contract2signals_.size());
}

void signal_dumper_t::recv(const msg_t & msg)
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
            mds_[md->contract] = md;
            contract2lastupdate_[md->contract] = 0L;
            logger_t::info("subscribe market data {} successfully total {}", md->contract, mds_.size());
        }
        else
        {
            logger_t::erro("cannot subscribe market data {}", md->contract);
        }
        return;
    }
    else if (msg.type==msg_t::PUB_SIG)
    {
        update_signals();
    }
    else if (msg.type==msg_t::PUB_MKT)
    {
    }
    else
    {
        logger_t::erro("unexpected msg type");
        return;
    }
}

void signal_dumper_t::update_signals()
{
    string contract;
    for (auto & it : mds_)
    {
        if (clock_range_.is_after(it.second->timestamps.exchange))
        {
            continue;
        }
        if (it.second->timestamps.exchange > contract2lastupdate_[it.first])
        {
            logger_t::verbose("update contract {} old {} new {}",
                              it.first,
                              contract2lastupdate_[it.first],
                              ((it.second)->timestamps).exchange);

            contract = it.first;
            contract2lastupdate_[it.first] = it.second->timestamps.exchange;
            break;
        }
    }

    if (contract=="")
    {
        return;
    }

    market_update_t market_update;
    auto md = mds_[contract];
    auto ptr_md = market_update.mutable_market_data();
    ptr_md->mutable_timestamps()->set_exchange(md->timestamps.exchange);
    ptr_md->mutable_timestamps()->set_dataserver(md->timestamps.dataserver);
    ptr_md->set_contract(md->contract);
    ptr_md->set_lastprice(md->lastprice);
    ptr_md->set_volume(md->volume);
    ptr_md->set_turnover(md->turnover);
    ptr_md->set_openinterest(md->openinterest);
    if (md->max_price > 0)
    {
        ptr_md->set_max_price(md->max_price);
    }
    if (md->min_price > 0)
    {
        ptr_md->set_min_price(md->min_price);
    }
    auto ask = ptr_md->add_ask();
    ask->set_price(md->ask[0].price);
    ask->set_volume(md->ask[0].volume);
    auto bid = ptr_md->add_bid();
    bid->set_price(md->bid[0].price);
    bid->set_volume(md->bid[0].volume);
    
    for (auto & it : contract2signals_[contract])
    {
        auto ptr_signal = market_update.add_signals();
        ptr_signal->set_name(signals_[it]->name);
        ptr_signal->set_value(signals_[it]->value);
        ptr_signal->set_time(signals_[it]->time);
        ptr_signal->set_local_time(signals_[it]->local_time);
        ptr_signal->set_contract(signals_[it]->contract);
        ptr_signal->set_is_ready(true);
    }
    
    count_++;
    if ((count_%1000)==0)
    {
        logger_t::info("{} lines have been processed", count_);
    }

    logger_t::verbose("market_update contract {} signal size {}",
                      market_update.mutable_market_data()->contract(),
                      market_update.signals_size());
    storage_->append(market_update);

    if (contract2count_.find(contract)==contract2count_.end())
    {
        contract2count_[contract] = 1;
    }
    else
    {
        contract2count_[contract] = contract2count_[contract] + 1;
    }
}

void signal_dumper_t::print_stat()
{
    logger_t::erro("num of contract {}",
                   contract2count_.size());
    
    for (auto & it : contract2count_)
    {
        logger_t::erro("contract {} count {}",
                       it.first, it.second);
    }
}
