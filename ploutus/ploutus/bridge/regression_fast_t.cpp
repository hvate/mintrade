/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 * @author Ping Xu
 */


#include "regression_fast_t.h"
#include "../i/sender_i.h"
#include "../i/receptor_i.h"
#include "../utils/symbol_parser_t.h"
#include "../utils/signal_parser_t.h"
#include "../signal/signal_t.h"
#include "../signal/market_data_t.h"
#include "../time/utils.h"
#include "protobuf/subscription_t.pb.h"
#include "protobuf/signal_t.pb.h"
#include "protobuf/market_data_t.pb.h"
#include "protobuf/order_t.pb.h"
#include "protobuf/market_update_t.pb.h"
#include "../trade/trade_server_t.h"
#include "../exchange/td_sim_i.h"
#include "../os/fstream.h"
#include "../../protobuf/msg_t.h"

#include <boost/filesystem/path.hpp>
#include <boost/endian/conversion.hpp>
#include <vector>
#include <unordered_map>
#include <cassert>
#include <cmath>

#include "../log/logger_t.h"

using namespace ploutus::bridge;
using ploutus::protobuf::subscription_signal_t;
using ploutus::protobuf::subscription_result_t;
using ploutus::protobuf::subscription_t;
using ploutus::protobuf::place_order_t;
using ploutus::protobuf::order_result_t;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::market_update_t;
using ploutus::protobuf::storage_t;
using ploutus::time::nano_in_day;
using ploutus::time::str2nano;
using ploutus::time::sec_to_nano;
using ploutus::time::nano_to_string;
using ploutus::utils::symbol_parser_t;
using ploutus::utils::signal_parser_t;
using ploutus::signal::signal_t;
using ploutus::signal::market_data_t;
using ploutus::exchange::td_sim_i;
using ploutus::trade::trade_server_t;
using boost::filesystem::path;
using boost::endian::little_to_native_inplace;
using ploutus::os::ifstream;
using std::vector;
using std::unordered_map;
using std::string;
using std::shared_ptr;
using ploutus::log::logger_t;

static const uint64_t day_open = str2nano("09:00:00");
static const uint64_t day_close = str2nano("15:00:00");
static const uint64_t night_open = str2nano("21:00:00");
static const uint64_t night_close = nano_in_day(str2nano("02:30:00"));

class regression_fast_t::ss_t: public i::sender_i
{
    public:
        virtual void send(
                msg_t & msg,
                std::shared_ptr<ploutus::i::receptor_i> receptor) final
        {
            if (msg.type == msg_t::SUB_SYM)
            {
                auto & sub_mkt = *static_cast<subscription_t *>(msg.buf);
                assert(sub_mkt.is_local());
                logger_t::verbose("sub sym {}", sub_mkt.name());
                assert(symbol_parser_t::has_contract(sub_mkt.name()));
                auto contract 
                    = symbol_parser_t::get_contract(sub_mkt.name());

                add_md(contract);
                msg_t ack = {msg_t::ACK_MKT, &name2md_[contract]};
                td_->recv(ack);
                receptor->recv(ack);
            }
            else if (msg.type == msg_t::SUB_SIG)
            {
                auto & sub_sig = *static_cast<subscription_signal_t *>(msg.buf);
                assert(sub_sig.is_local());
                logger_t::verbose("sub signal {}", sub_sig.subscription().name());
                const auto & name = sub_sig.subscription().name();
                add_signal(name);
                msg_t ack = {msg_t::ACK_SIG, &name2signal_[name]};
                receptor->recv(ack);
            }
            else if (msg.type == msg_t::UNS_SYM)
            {
                logger_t::info("[regression_fast_t] unsubscribe symbol");
                unsub_symbol = true;
            }
            else if (msg.type == msg_t::UNS_SIG)
            {
                logger_t::info("[regression_fast_t] unsubscribe signal");
                unsub_signal = true;
            }
            else
            {
                assert(false);
            }
        }
        void load(const string & filename)
        {
            path filepath(filename);
            ifs_.reset(new ifstream(filepath.string(),
                                    ifstream::binary));
            unsub_symbol = false;
            unsub_signal = false;
        }
        void set_td(std::shared_ptr<ploutus::exchange::td_sim_i> td)
        {
            td_ = td;
        }
        void check_stat()
        {
            logger_t::verbose("related map size {}", related_.size());
            for (auto & it : related_)
            {
                logger_t::verbose("related contract {}", it.first);
            }
            
            logger_t::verbose("signal map size {}", name2signal_.size());
            for (auto & it : name2signal_)
            {
                logger_t::verbose("subscribed signal {}", it.first); 
            }

            logger_t::verbose("symbol map size {}", name2md_.size());
            for (auto & it : name2md_)
            {
                logger_t::verbose("subscribed symbol {}", it.first);
            }
            if (related_.size()>0)
            {
                unsub_symbol = false;
                unsub_signal = false;
            }
        }
        bool run(bool & sig_update, bool & mkt_update)
        {
            uint32_t size = 0;
            ploutus::protobuf::market_update_t market_update;
            string data;
            if (ifs_->read((char*)&size, sizeof(size)))
            {
                little_to_native_inplace(size);
                data.resize(size);
                ifs_->read(&data[0], size);
                market_update.ParseFromString(data);
                update(market_update, sig_update, mkt_update);
                return true;
            }
            return false;
        }
        void update(const market_update_t & update,
                    bool & sig_update,
                    bool & mkt_update)
        {
            string contract = update.market_data().contract();
            if (related_.find(contract)==related_.end())
            {
                sig_update = false;
                mkt_update = false;
                return;
            }

            //sig_update = true;
            //output to buf
            market_update_t market_update;
            auto md = market_update.mutable_market_data();
            md->CopyFrom(update.market_data());

            uint64_t md_time = update.market_data().timestamps().exchange();
            uint64_t local_time = update.market_data().timestamps().dataserver();
            
            //string debug_string = "[contract] " + contract
            //    + " time " + nano_to_string(update.market_data().timestamps().exchange());
            if (name2md_.find(contract)!=name2md_.end())
            {
                name2md_[contract].timestamps.exchange = update.market_data().timestamps().exchange();
                name2md_[contract].timestamps.dataserver = update.market_data().timestamps().dataserver();
                name2md_[contract].lastprice = update.market_data().lastprice();
                name2md_[contract].volume = update.market_data().volume();
                name2md_[contract].turnover = update.market_data().turnover();
                name2md_[contract].bid[0].price = update.market_data().bid(0).price();
                name2md_[contract].bid[0].volume = update.market_data().bid(0).volume();
                name2md_[contract].ask[0].price = update.market_data().ask(0).price();
                name2md_[contract].ask[0].volume = update.market_data().ask(0).volume();
                name2md_[contract].openinterest = update.market_data().openinterest();
                if (update.market_data().has_max_price())
                {
                    name2md_[contract].max_price = update.market_data().max_price();
                }
                if (update.market_data().has_min_price())
                {
                    name2md_[contract].min_price = update.market_data().min_price();
                }
                if (update.market_data().has_lowest_price())
                {
                    name2md_[contract].lowest_price = update.market_data().lowest_price();
                }
                if (update.market_data().has_highest_price())
                {
                    name2md_[contract].highest_price = update.market_data().highest_price();
                }
                if (update.market_data().has_open_price())
                {
                    name2md_[contract].open_price = update.market_data().open_price();
                }
                mkt_update = true;
            }

            //debug_string = debug_string + " [signal]";
            for (int i = 0; i<update.signals_size(); i++)
            {
                if (name2signal_.find(update.signals(i).name())!=name2signal_.end())
                {
                    name2signal_[update.signals(i).name()].value = update.signals(i).value();
                    name2signal_[update.signals(i).name()].time = md_time;
                    name2signal_[update.signals(i).name()].local_time = local_time;
                    name2signal_[update.signals(i).name()].contract = update.market_data().contract();
                    
                    //debug_string = debug_string + " " + update.signals(i).name() + " " + nano_to_string(update.signals(i).time());
                    //output to buf
                    auto signal = market_update.add_signals();
                    signal->CopyFrom(update.signals(i));
                    sig_update = true;
                }
            }
            //logger_t::verbose("[debug_market_update] {}", debug_string);

            buf_.push_back(market_update);
            return;
        }
        void read_market_update(int idx, bool & mkt_update, bool & sig_update)
        {
            mkt_update = false;
            sig_update = false;
            market_update_t update = buf_.at(idx);
            string contract = update.market_data().contract();

            uint64_t md_time = update.market_data().timestamps().exchange();
            uint64_t local_time = update.market_data().timestamps().dataserver();
            //string debug_string = "[contract] " + contract
            //+ " time " + nano_to_string(update.market_data().timestamps().exchange());
            
            if (sub_symbol_.find(contract)!=sub_symbol_.end())
                //if (name2md_.find(contract)!=name2md_.end())
            {
                name2md_[contract].timestamps.exchange = update.market_data().timestamps().exchange();
                name2md_[contract].timestamps.dataserver = update.market_data().timestamps().dataserver();
                name2md_[contract].lastprice = update.market_data().lastprice();
                name2md_[contract].volume = update.market_data().volume();
                name2md_[contract].turnover = update.market_data().turnover();
                name2md_[contract].bid[0].price = update.market_data().bid(0).price();
                name2md_[contract].bid[0].volume = update.market_data().bid(0).volume();
                name2md_[contract].ask[0].price = update.market_data().ask(0).price();
                name2md_[contract].ask[0].volume = update.market_data().ask(0).volume();
                name2md_[contract].openinterest = update.market_data().openinterest();
                if (update.market_data().has_max_price())
                {
                    name2md_[contract].max_price = update.market_data().max_price();
                }
                if (update.market_data().has_min_price())
                {
                    name2md_[contract].min_price = update.market_data().min_price();
                }
                mkt_update = true;
            }

            //debug_string = debug_string + " [signal]";
            for (int i = 0; i<update.signals_size(); i++)
            {
                if (sub_signal_.find(update.signals(i).name())!=sub_signal_.end())
                {
                    name2signal_[update.signals(i).name()].value = update.signals(i).value();
                    name2signal_[update.signals(i).name()].time = md_time;
                    name2signal_[update.signals(i).name()].local_time = local_time;
                    name2signal_[update.signals(i).name()].contract = update.market_data().contract();
                    //debug_string = debug_string + " " + update.signals(i).name() + " " + nano_to_string(update.signals(i).time());
                    sig_update = true;
                }
            }
            //logger_t::verbose("[debug_market_update] {}", debug_string);
        }
        void reset()
        {
            for (auto &it : name2signal_)
            {
                it.second.value = NAN;
                it.second.time = 0L;
            }

            for (auto &it : name2md_)
            {
                it.second.timestamps.exchange = 0L;
            }
            unsub_symbol = false;
            unsub_signal = false;
            sub_symbol_.clear();
            sub_signal_.clear();
        }
    private:
        void add_signal(const string &name)
        {
            name2signal_[name].name = name;
            name2signal_[name].is_accept = true;
            name2signal_[name].value = NAN;
            name2signal_[name].time = 0L;
            add_related(symbol_parser_t::get_contract(signal_parser_t::get_port(name)));
            if (signal_parser_t::has_dep(name))
            {
                add_related(symbol_parser_t::get_contract(signal_parser_t::get_dep(name)));
            }
            sub_signal_[name] = 1;
        }
        void add_md(const string & contract)
        {
            name2md_[contract].contract = contract;
            name2md_[contract].timestamps.exchange = 0L;
            name2md_[contract].is_accept = true;

            add_related(contract);
            sub_symbol_[contract] = 1;
        }
        void add_related(const string & contract)
        {
            related_[contract] = 1;
        }
    public:
        vector<market_update_t> buf_;
        bool unsub_symbol;
        bool unsub_signal;
    private:
        unordered_map<string, signal_t> name2signal_;
        unordered_map<string, market_data_t> name2md_;
        unordered_map<string, int> related_;
        unordered_map<string, int> sub_symbol_;
        unordered_map<string, int> sub_signal_;
        shared_ptr<ifstream> ifs_;
        std::shared_ptr<ploutus::exchange::td_sim_i> td_;
};

regression_fast_t::regression_fast_t(
    const std::string & update_file,
    const std::string & tradingday,
    std::shared_ptr<ploutus::exchange::td_sim_i> td):
    ss_(new ss_t),
    td_(td),
    tradingday_(tradingday)
{
    ss_->load(update_file);
    ss_->set_td(td_);
    logger_t::verbose("bridge regreession_fast load update_file {}",
                      update_file);
}

uint64_t regression_fast_t::run(const std::string & strategy_name, bool force_break)
{
    int count = 0;
    if (ss_->buf_.empty())
    {
        core_ = core_t::new_strategy(
                    strategy_name,
                    tradingday_,
                    trade_server_t::new_trade_server(td_, true), ss_);
        core_->start();

        logger_t::warn("before run: bridge regression_fast loading a new file");
        core_->show_pnl();
        
        ss_->check_stat();
        bool mkt_update = false;
        bool sig_update = false;

        while (ss_->run(sig_update, mkt_update))
        {
            // first run never break since we need a completed cache
            // unless force_break_ is true(default value is false)
            if (ss_->unsub_symbol && ss_->unsub_signal && force_break)
            {
                break;
            }
            
            if (mkt_update && !ss_->unsub_symbol)
            {
                td_->recv(msg_t{msg_t::PUB_MKT, nullptr});
                core_->recv(msg_t{msg_t::PUB_MKT, nullptr});
            }
            if (sig_update && !ss_->unsub_signal)
            {
                core_->recv(msg_t{msg_t::PUB_SIG, nullptr});
                count++;
            }
            td_->process_orders();
            mkt_update = false;
            sig_update = false;
        }
    }
    else
    {
        ss_->reset();
        td_->reset();
        core_.reset();
        core_ = core_t::new_strategy(
                strategy_name,
                tradingday_,
                trade_server_t::new_trade_server(td_, true), ss_);
        core_->start();

        logger_t::warn("before run: bridge regression_fast reset size {}", ss_->buf_.size());
        core_->show_pnl();
        for (unsigned i=0; i<ss_->buf_.size(); i++)
        {
            if (ss_->unsub_symbol && ss_->unsub_signal)
            {
                break;
            }
            bool mkt_update = false;
            bool sig_update = false;
            ss_->read_market_update(i, mkt_update, sig_update);
            if (mkt_update && !ss_->unsub_symbol)
            {
                td_->recv(msg_t{msg_t::PUB_MKT, nullptr});
                core_->recv(msg_t{msg_t::PUB_MKT, nullptr});
            }
            if (sig_update && !ss_->unsub_signal)
            {
                core_->recv(msg_t{msg_t::PUB_SIG, nullptr});
                count ++;
            }
            td_->process_orders();
        }
    }
    logger_t::warn("after run: bridge regression_fast run {} updates", count);
    core_->show_pnl();
    return core_->get_count();
}

double regression_fast_t::get_total_pnl()
{
    return core_->get_pnl();
}

uint64_t regression_fast_t::get_lastupdate()
{
    return core_->get_lastupdate();
}

int regression_fast_t::get_rejected_order()
{
    return td_->get_rejected_order();
}

int regression_fast_t::get_filled_order()
{
    return td_->get_filled_order();
}

int regression_fast_t::get_cancel_qty()
{
    return td_->get_cancel_qty();
}

int regression_fast_t::get_filled_qty()
{
    return td_->get_filled_qty();
}

double regression_fast_t::get_slippage()
{
    return core_->get_slippage();
}

double regression_fast_t::get_pos_signal()
{
    return core_->get_pos_signal();
}

double regression_fast_t::get_neg_signal()
{
    return core_->get_neg_signal();
}
