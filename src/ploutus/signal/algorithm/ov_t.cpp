/* 2017 Ping Xu
 * All rights reserved.
 */
#include "ov_t.h"
#include "src/ploutus/protobuf/market_data_t.pb.h"
#include "src/ploutus/protobuf/utils.h"
#include <math.h>

using namespace ploutus::signal::algorithm;
using ploutus::protobuf::market_data_t;

void ov_t::process(const market_data_t &md)
{
    if (!protobuf::is_valid(md))
    {
        return;
    }
    
    datum_t<>::data_t data1 = 
    {
        uint64_t(md.timestamps().exchange()),
        double(md.openinterest())
    };
    datum1_.add(data1);
    
    datum_t<>::data_t data2 =
    {
        uint64_t(md.timestamps().exchange()),
        double(md.volume())
    };
    datum2_.add(data2);
}

double ov_t::get_val()
{
    assert(is_ready());
    if (datum1_.empty() || datum2_.empty())
    {
        return NAN;
    }
    else if (datum2_.back().val > datum2_.front().val)
    {
        return (datum1_.back().val-datum1_.front().val)
            / (datum2_.back().val-datum2_.front().val);
    }
    else
    {
        return NAN;
    }
}

//ov is a SHIFT signal, keep_extra is always 1
ov_t::ov_t(int64_t seconds)
    : datum1_(seconds, 1),
      datum2_(seconds, 1)
{
}
