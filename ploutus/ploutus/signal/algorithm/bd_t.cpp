/* 2017 Ping Xu
 * All rights reserved.
 */
#include "bd_t.h"
#include "protobuf/market_data_t.pb.h"
#include "../../protobuf/utils.h"
#include <cmath>

using namespace ploutus::signal::algorithm;
using ploutus::protobuf::market_data_t;

void bd_t::process(const market_data_t &md)
{
    if (!protobuf::is_valid(md))
    {
        return;
    }
    
    datum_t<>::data_t data = 
    {
        uint64_t(md.timestamps().exchange()),
        double(md.bid(0).volume()) / double(md.ask(0).volume())
    };
    datum_.add(data);
}

double bd_t::get_val()
{
    assert(is_ready());
    if (datum_.empty())
    {
        return NAN;
    }
    else
    {
        return pwr_(post_(
                        datum_.back().val,
                        datum_.front().val,
                        datum_.get_sum(),
                        datum_.get_size()));
    }
}


//bd always has "shift" as post_func, so keep_extra is alawys 1
bd_t::bd_t(
        pwr_func_t pwr,
        post_func_t post,
        int64_t seconds):
    pwr_(pwr),
    post_(post),
    datum_(seconds, 1)
{
}
