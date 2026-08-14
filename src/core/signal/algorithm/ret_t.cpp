/*
 * 2026 Hvate
 * All rights reserved.
 *
 * ret_t 实现 — 按 field 取 last/mid，窗口首尾差分得收益率。
 */

#include "ret_t.h"
#include "ploutus/protobuf/utils.h"

using ploutus::protobuf::market_data_t;
using namespace ploutus::signal::algorithm;

static double _log(double v)
{
    return std::log(v);
}

//ret is a SHIFT signal, keep_extra is always 1
ret_t::ret_t(field_func_t field_func, int64_t seconds)
  : field_func_(field_func), datum_(seconds, 1)
{
}

/** 每 tick：field_func(last/mid) 入 datum_。 */
void ret_t::process(const market_data_t& md)
{
    if (!protobuf::is_valid(md))
    {
        return;
    }

    datum_t<>::data_t data = { uint64_t(md.timestamps().exchange()), field_func_(md) };
    datum_.add(data);
}

/** 1000×log(back/front) 对数收益率（SHIFT）。 */
double ret_t::get_val()
{
    assert(is_ready());
    if (datum_.empty())
    {
        return NAN;
    }
    else
    {
        double front_val = datum_.front().val;
        double back_val  = datum_.back().val;
        if (front_val <= 0.0 || back_val <= 0.0)
        {
            return NAN;
        }
        return 1000.0 * _log(back_val / front_val);
    }
}

