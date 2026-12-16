/*
 * 2026 Hvate
 * All rights reserved.
 *
 * entry_i 实现 — 日期、时间两列的读写。
 */

#include "entry_i.h"

using namespace ploutus::db;
using ploutus::i::serializer_i;
using ploutus::i::deserializer_i;
using ploutus::time::calendar_time_t;

entry_i::entry_i(const calendar_time_t& time)
  : time_(time)
{
}

calendar_time_t entry_i::get_time() const
{
    return time_;
}

void entry_i::do_serialize(serializer_i& srlz) const
{
    srlz.prepare()
        .emit(time_.date_str())
        .emit(time_.time_str())
        .emit(*this)
        .commit();
}

void entry_i::do_deserialize(deserializer_i& drlz)
{
    std::string datestr, timestr;
    drlz.refresh()
        .absorb(datestr)
        .absorb(timestr)
        .absorb(*this)
        .finish();
    time_ = calendar_time_t(datestr, timestr);
}
