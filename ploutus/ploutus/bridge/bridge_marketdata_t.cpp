/*
 * Copyright 2018 YanYun Tech Co., Ltd.
 * All rights reserved.
 * @author Ping Xu
 */


#include "bridge_marketdata_t.h"
#include "bridge_t.h"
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
#include "../trade/trade_server_t.h"
#include "../exchange/td_sim_i.h"
#include "../os/fstream.h"
#include "../../protobuf/msg_t.h"
#include "../exchange/md_monitor_t.h"

#include <boost/filesystem/path.hpp>
#include <boost/endian/conversion.hpp>
#include <vector>
#include <unordered_map>
#include <set>
#include <cassert>
#include <cmath>

#include "../log/logger_t.h"

using namespace ploutus::bridge;
using ploutus::protobuf::subscription_result_t;
using ploutus::protobuf::unsubscription_result_t;
using ploutus::protobuf::subscription_t;
using ploutus::protobuf::msg_t;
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
using ploutus::exchange::md_monitor_t;

static const uint64_t day_open = str2nano("09:00:00");
static const uint64_t day_close = str2nano("15:00:00");
static const uint64_t night_open = str2nano("21:00:00");
static const uint64_t night_close = nano_in_day(str2nano("02:30:00"));

class bridge_marketdata_t::ss_t:
    public ploutus::i::sender_i,
    public md_monitor_t
{
    public:
        ss_t(
            const std::string inputfile,
            std::shared_ptr<ploutus::exchange::td_sim_i> td)
        {
            td_  = td;
            path filepath(inputfile);
            ifs_.reset(new ifstream(filepath.string(),
                                    ifstream::binary));
        }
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
                msg_t ack = {msg_t::ACK_MKT, &contract2md_[contract]};
                td_->recv(ack);
                receptor->recv(ack);
                register_receptor(contract, receptor);
            }
            else if (msg.type == msg_t::SUB_SIG)
            {
            }
            else if (msg.type == msg_t::UNS_SYM)
            {
                logger_t::info("[bridge_marketdata_t] unsubscribe symbol");
                std::set<std::string> unused_contracts;
                unregister_receptor(receptor, unused_contracts);

                unsubscription_result_t result;
                result.set_is_complete(true);
                msg_t msg = { msg_t::AKU_MKT, &result };
                receptor->recv(msg);
            }
            else if (msg.type == msg_t::UNS_SIG)
            {
            }
            else
            {
                assert(false);
            }
        }

        void check_stat()
        {
            for (auto const & it : contract2md_)
            {
                std::vector<std::shared_ptr<ploutus::i::receptor_i>> receptors = find_receptors(it.first);
                logger_t::verbose("[bridge_marketdata_t] contract {} strat {}",
                                  it.first, receptors.size());
                
            }
        }
        bool run_md(std::string & contract)
        {
            uint32_t size = 0;
            ploutus::protobuf::market_data_t md;
            string data;
            if (ifs_->read((char*)&size, sizeof(size)))
            {
                little_to_native_inplace(size);
                data.resize(size);
                ifs_->read(&data[0], size);
                md.ParseFromString(data);
                contract = md.contract();
                update_md(md);
                return true;
            }
            return false;
        }
    void update_md(const ploutus::protobuf::market_data_t & md)
        {
            std::string contract = md.contract();
            uint64_t md_time = md.timestamps().exchange();
            uint64_t local_time = md.timestamps().dataserver();
            if (contract2md_.find(contract)!=contract2md_.end())
            {
                contract2md_[contract].timestamps.exchange = md.timestamps().exchange();
                contract2md_[contract].timestamps.dataserver = md.timestamps().dataserver();
                contract2md_[contract].lastprice = md.lastprice();
                contract2md_[contract].volume = md.volume();
                contract2md_[contract].turnover = md.turnover();
                contract2md_[contract].bid[0].price = md.bid(0).price();
                contract2md_[contract].bid[0].volume = md.bid(0).volume();
                contract2md_[contract].ask[0].price = md.ask(0).price();
                contract2md_[contract].ask[0].volume = md.ask(0).volume();
                contract2md_[contract].openinterest = md.openinterest();
                if (md.has_max_price())
                {
                    contract2md_[contract].max_price = md.max_price();
                }
                if (md.has_min_price())
                {
                    contract2md_[contract].min_price = md.min_price();
                }
                if (md.has_lowest_price())
                {
                    contract2md_[contract].lowest_price = md.lowest_price();
                }
                if (md.has_highest_price())
                {
                    contract2md_[contract].highest_price = md.highest_price();
                }
                if (md.has_open_price())
                {
                    contract2md_[contract].open_price = md.open_price();
                }
            }
        }
    private:
        void add_md(const string & contract)
        {
            contract2md_[contract].contract = contract;
            contract2md_[contract].timestamps.exchange = 0L;
            contract2md_[contract].is_accept = true;
        }
    private:
        unordered_map<string, market_data_t> contract2md_;
        shared_ptr<ifstream> ifs_;
        std::shared_ptr<ploutus::exchange::td_sim_i> td_;
};

bridge_marketdata_t::bridge_marketdata_t(
    const std::string & inputfile,
    const std::string & tradingday,
    std::shared_ptr<ploutus::exchange::td_sim_i> td):
    bridge_t(td),
    ss_(new ss_t(inputfile, td)),
    tradingday_(tradingday)
{
    logger_t::verbose(
        "bridge regreession_multi load update_file {}", inputfile);
}

void bridge_marketdata_t::add_strategy(const std::string & strategy)
{
    std::shared_ptr<bridge_t::strat_t> strat = bridge_t::strat_t::new_strategy(
        strategy,
        tradingday_,
        trade_server_t::new_trade_server(td_, true), ss_);
    strat->start();
    strat->show_pnl();
    strats_.push_back(strat);
}

uint64_t bridge_marketdata_t::run()
{
    uint64_t count = 0;
    std::string contract;
    std::vector<std::shared_ptr<ploutus::i::receptor_i>> receptors;
    while(ss_->run_md(contract))
    {
        if (ss_->empty())
        {
            break;
        }

        receptors = ss_->find_receptors(contract);
        if (receptors.empty())
        {
            continue;
        }

        td_->recv(msg_t{msg_t::PUB_MKT, nullptr});
        for (auto receptor : receptors)
        {
            receptor->recv(msg_t{msg_t::PUB_MKT, nullptr});
        }
        td_->process_orders();
        
        contract = "";
        receptors.clear();
    }
    for (auto s : strats_)
    {
        s->show_pnl();
        count += s->get_count();
    }
    return count;
}
