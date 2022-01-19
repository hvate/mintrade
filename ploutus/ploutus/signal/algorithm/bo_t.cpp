/* 2017 Ping Xu
 * All rights reserved.
 */
#include "bo_t.h"
#include "protobuf/market_data_t.pb.h"
#include "../../protobuf/utils.h"
#include <cmath>

using namespace ploutus::signal::algorithm;
using ploutus::protobuf::market_data_t;

void bo_t::process(const market_data_t &md)
{
    if (!protobuf::is_valid(md))
    {
        return;
    }
    
    datum_t<>::data_t data = 
    {
        uint64_t(md.timestamps().exchange()),
        (md.ask(0).price() - md.bid(0).price()) / ticksize_
    };
    datum_.add(data);
}

double bo_t::get_val()
{
    assert(is_ready());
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

bo_t::bo_t(
        post_func_t post,
        size_t keep_extra,
        int64_t seconds,
        double ticksize):
    post_(post),
    datum_(seconds, keep_extra),
    ticksize_(ticksize)
{
}
