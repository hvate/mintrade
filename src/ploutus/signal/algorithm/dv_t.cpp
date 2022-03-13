/* 2017 Ping Xu
 * All rights reserved.
 */
#include "dv_t.h"
#include "src/ploutus/protobuf/utils.h"
#include "src/ploutus/protobuf/market_data_t.pb.h"
#include <math.h>

using namespace ploutus::signal::algorithm;
using ploutus::protobuf::market_data_t;

void dv_t::process(const market_data_t &md)
{
    if (!protobuf::is_valid(md))
    {
        return;
    }
    
    datum_t<>::data_t data = 
    {
        uint64_t(md.timestamps().exchange()),
        double(md.volume())
    };
    datum1_.add(data);
    datum2_.add(data);
}

double dv_t::get_val()
{
    assert(is_ready());
    if (datum2_.empty() || datum1_.empty())
    {
        return NAN;
    }
    else if (datum2_.back().val > datum2_.front().val)
    {
        return (datum1_.back().val-datum1_.front().val) / (datum2_.back().val-datum2_.front().val);
    }
    else
    {
        return NAN;
    }
}

//dv is a SHIFT signal, keep_extra is always 1
dv_t::dv_t(int64_t seconds)
    : datum1_(seconds, 1),
      datum2_(seconds*3, 1)
{
}
