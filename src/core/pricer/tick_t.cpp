/*
 * 2026 Hvate
 * All rights reserved.
 *
 * tick_t 实现 — 字段读写、相等比较、记录类型。
 */

#include "tick_t.h"

using namespace ploutus::pricer;
using ploutus::db::entry_i;
using ploutus::i::serializer_i;
using ploutus::i::deserializer_i;
using ploutus::time::calendar_time_t;

tick_t::tick_t(const calendar_time_t& time, const double& price, const uint64_t& volume, const double& bid_price, const uint64_t& bid_volume, const double& ask_price, const uint64_t& ask_volume)
  : entry_i(time),
    price_(price),
    volume_(volume),
    bid_price_(bid_price),
    bid_volume_(bid_volume),
    ask_price_(ask_price),
    ask_volume_(ask_volume)
{
}

void tick_t::do_emit(serializer_i& srlz) const
{
    srlz.emit(price_)
        .emit(volume_)
        .emit(bid_price_)
        .emit(bid_volume_)
        .emit(ask_price_)
        .emit(ask_volume_);
}

void tick_t::do_absorb(deserializer_i& drlz)
{
    drlz.absorb(price_)
        .absorb(volume_)
        .absorb(bid_price_)
        .absorb(bid_volume_)
        .absorb(ask_price_)
        .absorb(ask_volume_);
}

oitick_t::oitick_t(const calendar_time_t& time, const double& price, const uint64_t& volume, const double& bid_price, const uint64_t& bid_volume, const double& ask_price, const uint64_t& ask_volume, const uint64_t& open_interest)
  : entry_i(time),
    price_(price),
    volume_(volume),
    bid_price_(bid_price),
    bid_volume_(bid_volume),
    ask_price_(ask_price),
    ask_volume_(ask_volume),
    open_interest_(open_interest)
{
}

void oitick_t::do_emit(serializer_i& srlz) const
{
    srlz.emit(price_)
        .emit(volume_)
        .emit(bid_price_)
        .emit(bid_volume_)
        .emit(ask_price_)
        .emit(ask_volume_)
        .emit(open_interest_);
}

void oitick_t::do_absorb(deserializer_i& drlz)
{
    drlz.absorb(price_)
        .absorb(volume_)
        .absorb(bid_price_)
        .absorb(bid_volume_)
        .absorb(ask_price_)
        .absorb(ask_volume_)
        .absorb(open_interest_);
}

namespace ploutus
{
    namespace pricer
    {
        bool operator == (const tick_t& t1, const tick_t& t2)
        {
            const entry_i* e1 = &t1, *e2 = &t2;
            return (*e1) == (*e2)
                && t1.ask_price_ == t2.ask_price_
                && t1.ask_volume_ == t2.ask_volume_
                && t1.bid_price_ == t2.bid_price_
                && t1.bid_volume_ == t2.bid_volume_
                && t1.price_ == t2.price_
                && t1.volume_ == t2.volume_;
        }

        bool operator == (const oitick_t& t1, const oitick_t& t2)
        {
            const entry_i* e1 = &t1, *e2 = &t2;
            return (*e1) == (*e2)
                && t1.ask_price_ == t2.ask_price_
                && t1.ask_volume_ == t2.ask_volume_
                && t1.bid_price_ == t2.bid_price_
                && t1.bid_volume_ == t2.bid_volume_
                && t1.price_ == t2.price_
                && t1.volume_ == t2.volume_
                && t1.open_interest_ == t2.open_interest_;
        }

    }
}

std::string tick_type_t::tag() const
{
    return "tick";
}

tick_type_t::entry_ptr_t tick_type_t::new_entry() const
{
    return entry_ptr_t(new tick_t);
}

std::string oitick_type_t::tag() const
{
    return "tick";
}

tick_type_t::entry_ptr_t oitick_type_t::new_entry() const
{
    return entry_ptr_t(new oitick_t);
}
