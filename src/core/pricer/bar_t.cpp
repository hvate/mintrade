/*
 * 2026 Hvate
 * All rights reserved.
 *
 * bar_t / oibar_t 实现 — 按成交更新 K 线、字段读写、记录类型。
 */

#include "bar_t.h"

using namespace ploutus::pricer;
using ploutus::db::entry_i;
using ploutus::i::serializer_i;
using ploutus::i::deserializer_i;
using ploutus::time::calendar_time_t;

bar_t::bar_t(const calendar_time_t& time, const double& price, const uint64_t& volume)
  : entry_i(time), open_(price), high_(price), low_(price), close_(price), volume_(volume)
{
}

void bar_t::update(const double& price, const uint64_t& new_volume)
{
    close_ = price;
    high_ = std::max(price, high_);
    low_ = std::min(price, low_);
    volume_ += new_volume;
}

void bar_t::do_emit(serializer_i& srlz) const
{
    srlz.emit(open_)
        .emit(close_)
        .emit(high_)
        .emit(low_)
        .emit(volume_);
}

void bar_t::do_absorb(deserializer_i& drlz)
{
    drlz.absorb(open_)
        .absorb(close_)
        .absorb(high_)
        .absorb(low_)
        .absorb(volume_);
}

oibar_t::oibar_t(const calendar_time_t& time, const double& open, const double& high, const double& low, const double& close, const uint64_t& volume, const uint64_t& oi)
  : entry_i(time), open_(open), high_(high), low_(low), close_(close), volume_(volume), open_interest_(oi)
{
}

void oibar_t::do_emit(serializer_i& srlz) const
{
    srlz.emit(open_)
        .emit(close_)
        .emit(high_)
        .emit(low_)
        .emit(volume_)
        .emit(open_interest_);
}

void oibar_t::do_absorb(deserializer_i& drlz)
{
    drlz.absorb(open_)
        .absorb(close_)
        .absorb(high_)
        .absorb(low_)
        .absorb(volume_)
        .absorb(open_interest_);
}

bar_type_t::bar_type_t(const ploutus::time::minutes_t& inter)
{
    tag_ = std::to_string(ploutus::time::duration_t(inter).minutes()) + "m";
}

std::string bar_type_t::tag() const
{
    return tag_;
}

bar_type_t::entry_ptr_t bar_type_t::new_entry() const
{
    return entry_ptr_t(new bar_t);
}

oibar_type_t::oibar_type_t(const std::string& tag)
  : tag_(tag)
{
}

std::string oibar_type_t::tag() const
{
    return tag_;
}

oibar_type_t::entry_ptr_t oibar_type_t::new_entry() const
{
    return entry_ptr_t(new oibar_t);
}
