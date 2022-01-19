/* 2016 Zhenyu Wu & Ping Xu
 * All rights reserved.
 */
#include "cacher_t.h"
#include "protobuf/subscription_t.pb.h"
#include "protobuf/market_data_t.pb.h"
#include "protobuf/signal_t.pb.h"

#include "../../log/logger_t.h"
#include <algorithm>
#include <cmath>

using namespace ploutus::signal;
using ploutus::protobuf::subscription_result_t;
using ploutus::protobuf::msg_t;
using ploutus::log::logger_t;
using ploutus::i::receptor_i;

using std::shared_ptr;

static const char * const _LOG = "[SignalCacher]";

cacher_t::cacher_t(
        const shared_ptr<receptor_i> & receptor,
        const shared_ptr<pinger_t> & pinger):
    receptor_(receptor),
    pinger_(pinger)
{
    signal_.time = 0;
}

cacher_t::~cacher_t()
{
}

void cacher_t::recv(const msg_t & msg)
{
    switch (msg.type)
    {
        case msg_t::ACK_SIG:
            {
                auto & result 
                    = *reinterpret_cast<const subscription_result_t*>(msg.buf);
                signal_.name = result.name();
                signal_.value = NAN;
                signal_.is_accept = result.is_accept();
                msg_t ack = {msg_t:: ACK_SIG, &signal_};
                receptor_->recv(ack);
            }
            return;
        case msg_t::PUB_SIG:
            {
                auto & sig 
                    = *reinterpret_cast<const protobuf::signal_t*>(msg.buf);
                signal_.value = sig.value();
                signal_.time = sig.time();
                signal_.local_time = sig.local_time();
                signal_.contract = sig.contract();
                pinger_->bingo();
            }
            return;
        default:
            logger_t::warn("{} recv unexpected sig type msg", _LOG);
            return;
    }
}

md_cacher_t::md_cacher_t(
        const shared_ptr<receptor_i> & receptor,
        const shared_ptr<pinger_t> & pinger):
    receptor_(receptor),
    pinger_(pinger)
{
    md_.timestamps.exchange = 0;
    md_.timestamps.dataserver = 0;
}

md_cacher_t::~md_cacher_t()
{
}

void md_cacher_t::recv(const msg_t & msg)
{
    switch (msg.type)
    {
        case msg_t::ACK_MKT:
            {
                auto & result 
                    = *reinterpret_cast<const subscription_result_t*>(msg.buf);
                md_.contract = result.name();
                md_.is_accept = result.is_accept();
                msg_t ack = {msg_t:: ACK_MKT, &md_};
                receptor_->recv(ack);
            }
            return;
        case msg_t::PUB_MKT:
            {
                auto & md 
                    = *reinterpret_cast<const protobuf::market_data_t*>(msg.buf);
                md_.timestamps.exchange = md.timestamps().exchange();
                md_.timestamps.dataserver = md.timestamps().dataserver();
                md_.lastprice = md.lastprice();
                md_.volume = md.volume();
                md_.turnover = md.turnover();
                md_.openinterest = md.openinterest();
                size_t size = std::min(size_t(md.bid_size()), sizeof(md_.bid));
                for (size_t i = 0; i < size; ++i)
                {
                    md_.bid[i].price = md.bid(i).price();
                    md_.bid[i].volume = md.bid(i).volume();
                }
                size = std::min(size_t(md.ask_size()), sizeof(md_.ask));
                for (size_t i = 0; i < size; ++i)
                {
                    md_.ask[i].price = md.ask(i).price();
                    md_.ask[i].volume = md.ask(i).volume();
                }
                md_.max_price = md.max_price();
                md_.min_price = md.min_price();
                md_.open_price = md.open_price();
                md_.highest_price = md.highest_price();
                md_.lowest_price = md.lowest_price();
                receptor_->recv(msg_t{msg_t::PUB_MKT, nullptr});
                if (pinger_)
                {
                    pinger_->bingo();
                }
            }
            return;
        case msg_t::AKU_MKT:
            receptor_->recv(msg);
            return;
        default:
            logger_t::warn("{} recv unexpected mkt type msg", _LOG);
            return;
    }
}

