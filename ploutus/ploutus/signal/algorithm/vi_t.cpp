/* 2016 Zhenyu Wu, Ping Xu
 * All rights reserved.
 */

#include "vi_t.h"
#include "protobuf/market_data_t.pb.h"
#include "../../log/logger_t.h"
#include "../../protobuf/utils.h"

using namespace ploutus::signal::algorithm;
using ploutus::protobuf::market_data_t;
using ploutus::log::logger_t;

void vi_t::process(const market_data_t &md)
{
    if (!protobuf::is_valid(md))
    {
        return;
    }
    
    double ret = 1.0;
    if (!raw_datum_.empty())
    {
        ret = field_func_(md) / raw_datum_.back().px;
    }
    data_t data =
    {
        md.timestamps().exchange(),
        ret,
        field_func_(md)
    };
    //logger_t::verbose("[vi_t] add data. type {} val {}",
    //                  field_func_(md), ret);
    raw_datum_.add(data);
    //logger_t::verbose("[vi_t] front {} back {} size {}",
    //                  datum_.front().val, datum_.back().val, datum_.get_size());

    if (raw_datum_.is_ready())
    {
        datum_t<>::data_t std_data=
        {
            md.timestamps().exchange(),
            raw_datum_.get_sample_standard_deviation()
        };
        //logger_t::verbose("vi_t add std {}", std_data.val);
        datum_.add(std_data);
        //logger_t::verbose("vi_t std front {} back {} size {}",
        //                  datum_.front().val, datum_.back().val, datum_.get_size());
    }
}

double vi_t::get_val()
{
    if (datum_.empty())
    {
        return NAN;
    }
    else
    {
        return 10000.0 * post_(
            datum_.back().val,
            datum_.front().val,
            datum_.get_sum(),
            datum_.get_size());
    }
}

vi_t::vi_t(
    field_func_t field_func,
    post_func_t post,
    size_t keep_extra,
    uint64_t seconds,
    uint64_t std_seconds):
field_func_(field_func),
post_(post),
raw_datum_(std_seconds, 0),
datum_(seconds, keep_extra)
{
}
