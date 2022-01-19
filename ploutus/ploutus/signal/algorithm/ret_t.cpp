/* 2016 Ping Xu
 * All rights reserved.
 */
#include "ret_t.h"
#include "protobuf/market_data_t.pb.h"
#include "../../log/logger_t.h"
#include "../../protobuf/utils.h"
#include <deque>
#include <cmath>

using namespace ploutus::signal::algorithm;
using ploutus::protobuf::market_data_t;
using ploutus::log::logger_t;
using std::deque;
using std::log;

static double _log(double v)
{
    return log(v);
}

void ret_t::process(const market_data_t &md)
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
}

double ret_t::get_val()
{
    assert(is_ready());
    if (datum_.empty())
    {
        return NAN;
    }
    else
    {
        return 1000.0 * _log(datum_.back().val / datum_.front().val);
    }
}

//ret is a SHIFT signal, keep_extra is always 1
ret_t::ret_t(
	     field_func_t field_func,
	     int64_t seconds):
    field_func_(field_func),
    datum_(seconds, 1)
{
}

