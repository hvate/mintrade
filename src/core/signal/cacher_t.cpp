/*
 * 2026 Hvate
 * All rights reserved.
 *
 * cacher_t 实现 — ACK_SIG/ACK_MKT 将 protobuf 转为原生结构体，PUB_* 刷新 value/time 后转发。
 */

#include "cacher_t.h"
#include "ploutus/log/logger_t.h"
#include "protobuf/signal_t.pb.h"
#include "protobuf/market_data_t.pb.h"
#include "protobuf/subscription_t.pb.h"

using namespace ploutus::signal;
using ploutus::i::receptor_i;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::subscription_result_t;

static const char* const _LOG = "[SignalCacher]";

cacher_t::cacher_t(const std::shared_ptr<receptor_i>& receptor, const std::shared_ptr<pinger_t>& pinger)
  : pinger_(pinger), receptor_(receptor)
{
    signal_.time = 0;
}

cacher_t::~cacher_t()
{
}

void cacher_t::recv(const msg_t& msg)
{
    switch(msg.type)
    {
        case msg_t::ACK_SIG:
        {
            auto& result = *reinterpret_cast<const subscription_result_t*>(msg.buf);
            signal_.name = result.name();
            signal_.value = NAN;
            signal_.is_accept = result.is_accept();
            msg_t ack = { msg_t:: ACK_SIG, &signal_ };
            if (auto receptor = receptor_.lock())
            {
                receptor->recv(ack);
            }
        }
        return;

        case msg_t::PUB_SIG:
        {
            auto& sig = *reinterpret_cast<const protobuf::signal_t*>(msg.buf);
            signal_.time = sig.time();
            signal_.value = sig.value();
            signal_.contract = sig.contract();
            signal_.local_time = sig.local_time();
            pinger_->bingo();
        }
        return;

        default:
            PLOUTUS_LOGW("{} recv unexpected sig type msg", _LOG);
            return;
    }
}

md_cacher_t::md_cacher_t(const std::shared_ptr<receptor_i>& receptor, const std::shared_ptr<pinger_t>& pinger)
  : pinger_(pinger), receptor_(receptor)
{
    md_.timestamps.exchange = 0;
    md_.timestamps.dataserver = 0;
}

md_cacher_t::~md_cacher_t()
{
}

void md_cacher_t::recv(const msg_t& msg)
{
    switch (msg.type)
    {
        case msg_t::ACK_MKT:
        {
            auto& result = *reinterpret_cast<const subscription_result_t*>(msg.buf);
            md_.contract = result.name();
            md_.is_accept = result.is_accept();
            msg_t ack = { msg_t:: ACK_MKT, &md_ };
            if (auto receptor = receptor_.lock())
            {
                receptor->recv(ack);
            }
        }
        return;

        case msg_t::PUB_MKT:
        {
            auto& md = *reinterpret_cast<const protobuf::market_data_t*>(msg.buf);
            md_.volume = md.volume();
            md_.turnover = md.turnover();
            md_.lastprice = md.lastprice();
            md_.openinterest = md.openinterest();
            md_.timestamps.exchange = md.timestamps().exchange();
            md_.timestamps.dataserver = md.timestamps().dataserver();

            size_t max_bid = sizeof(md_.bid) / sizeof(md_.bid[0]);
            size_t size = std::min(size_t(md.bid_size()), max_bid);

            for (size_t i = 0; i < size; ++i)
            {
                md_.bid[i].price = md.bid(i).price();
                md_.bid[i].volume = md.bid(i).volume();
            }
            
            size_t max_ask = sizeof(md_.ask) / sizeof(md_.ask[0]);
            size = std::min(size_t(md.ask_size()), max_ask);
            for (size_t i = 0; i < size; ++i)
            {
                md_.ask[i].price = md.ask(i).price();
                md_.ask[i].volume = md.ask(i).volume();
            }

            md_.max_price = md.max_price();
            md_.min_price = md.min_price();
            md_.open_price = md.open_price();
            md_.lowest_price = md.lowest_price();
            md_.highest_price = md.highest_price();

            msg_t ack = { msg_t::PUB_MKT, nullptr };
            if (auto receptor = receptor_.lock())
            {
                receptor->recv(ack);
            }

            if (pinger_)
            {
                pinger_->bingo();
            }
        }
        return;

        case msg_t::AKU_MKT:
        {
            if (auto receptor = receptor_.lock())
            {
                receptor->recv(msg);
            }
        }
        return;

        default:
            PLOUTUS_LOGW("{} recv unexpected mkt type msg", _LOG);
            return;
    }
}

