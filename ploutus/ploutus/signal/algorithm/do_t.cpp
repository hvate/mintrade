/* 2017 Ping Xu
 * All rights reserved.
 */
#include "do_t.h"
#include "protobuf/market_data_t.pb.h"
#include "../../protobuf/utils.h"
#include <cmath>

using namespace ploutus::signal::algorithm;
using ploutus::protobuf::market_data_t;

void do_t::process(const market_data_t &md)
{
    if (!protobuf::is_valid(md))
    {
        return;
    }
    
    datum_t<>::data_t data = 
    {
        uint64_t(md.timestamps().exchange()),
        double(md.openinterest())
    };
    datum1_.add(data);
    datum2_.add(data);
}

double do_t::get_val()
{
    assert(is_ready());
    if (datum1_.empty() || datum2_.empty())
    {
        return NAN;
    }
    else
    {
        return pwr_((datum1_.back().val-datum1_.front().val)
                    - (datum2_.back().val-datum2_.front().val)/3);
    }
}

//do is a SHIFT strategy, keep_extra is always 1
do_t::do_t(
    pwr_func_t pwr,
    int64_t seconds):
    pwr_(pwr),
    datum1_(seconds, 1),
    datum2_(seconds*3, 1)
{
}
