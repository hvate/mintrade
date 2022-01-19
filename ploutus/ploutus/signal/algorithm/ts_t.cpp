/* 2017 Ping Xu
 * All rights reserved.
 */
#include "ts_t.h"
#include "protobuf/market_data_t.pb.h"
#include "../../protobuf/utils.h"
#include <cmath>

using namespace ploutus::signal::algorithm;
using ploutus::protobuf::market_data_t;
using std::sqrt;

void ts_t::process(const market_data_t &md)
{
    if (!protobuf::is_valid(md))
    {
        return;
    }
    
    datum_t<>::data_t data = 
    {
        uint64_t(md.timestamps().exchange()),
        field_func_(md)
    };
    datum_.add(data);
    skew_ = sqrt(((md.ask(0).price()+md.bid(0).price())/2 - md.bid(0).price()) / ticksize_);
}

double ts_t::get_val()
{
    assert(is_ready());
    if (datum_.empty())
    {
        return NAN;
    }
    else
    {
        double val = post_(
            datum_.back().val,
            datum_.front().val,
            datum_.get_sum(),
            datum_.get_size());
        return pwr_(val/skew_);
    }
}

ts_t::ts_t(
        field_func_t field_func,
        pwr_func_t pwr,
        post_func_t post,
        size_t keep_extra,
        int64_t seconds,
        double ticksize):
    field_func_(field_func),
    pwr_(pwr),
    post_(post),
    datum_(seconds, keep_extra),
    ticksize_(ticksize),
    skew_(0.5)
{
}
