/* 2016 Zhenyu Wu, Ping Xu
 * All rights reserved.
 */
#include "bv_t.h"
#include "protobuf/market_data_t.pb.h"
#include "../../log/logger_t.h"
#include "../../protobuf/utils.h"
#include <cmath>

using namespace ploutus::signal::algorithm;
using ploutus::protobuf::market_data_t;
using ploutus::log::logger_t;
using std::sqrt;

void bv_t::process(const market_data_t &md)
{
    if (!protobuf::is_valid(md))
    {
        return;
    }
    
    double tick = sqrt((md.ask(0).price()-md.bid(0).price()) / ticksize_);
    datum_t<>::data_t data = 
    {
        uint64_t(md.timestamps().exchange()),
        pwr_(calc_(md.bid(0).volume(), md.ask(0).volume(), tick))
    };
    //logger_t::verbose("[bv_t] add {} bv1 {} av1 {}",
    //                  data.val, int(md.bid(0).volume()), int(md.ask(0).volume()));
    datum_.add(data);
    //logger_t::verbose("[bv_t] sum {} size {} front {} back {}",
    //                  datum_.get_sum(), datum_.get_size(), datum_.front().val, datum_.back().val);
    
}

double bv_t::get_val()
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

bv_t::bv_t(
        calc_func_t calc,
        pwr_func_t pwr,
        post_func_t post,
        size_t keep_extra,
        int64_t seconds,
        double ticksize):
    calc_(calc),
    pwr_(pwr),
    post_(post),
    ticksize_(ticksize),
    datum_(seconds, keep_extra)
{
}
