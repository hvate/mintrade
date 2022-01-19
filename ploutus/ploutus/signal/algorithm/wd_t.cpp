/* 2016 Zhenyu Wu, Ping Xu
 * All rights reserved.
 */

#include "wd_t.h"
#include "protobuf/market_data_t.pb.h"
#include "../../log/logger_t.h"
#include "../../protobuf/utils.h"

using namespace ploutus::signal::algorithm;
using ploutus::protobuf::market_data_t;
using ploutus::log::logger_t;


void wd_t::process(const market_data_t &md)
{
    if (!protobuf::is_valid(md))
    {
        return;
    }
    
    datum_t<>::data_t data =
    {
        uint64_t(md.timestamps().exchange()),
        field_func_(md)
            - (md.ask(0).price() * md.ask(0).volume()
                    + md.bid(0).price() * md.bid(0).volume())
            / (md.ask(0).volume() + md.bid(0).volume())
    };
    datum_.add(data);
}

double wd_t::get_val()
{
    if (datum_.empty())
    {
        return NAN;
    }
    else
    {
        return post_(
            datum_.back().val,
            datum_.front().val,
            datum_.get_sum(),
            datum_.get_size());
    }
}

wd_t::wd_t(
    field_func_t field_func,
    post_func_t post,
    size_t keep_extra,
    uint64_t seconds):
field_func_(field_func),
post_(post),
datum_(seconds, keep_extra)
{
}
