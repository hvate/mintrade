/*
 * 2026 Hvate
 * All rights reserved.
 *
 * bd_t 实现 — 买一/卖一量比经 pwr 后窗口聚合。
 */
#include "bd_t.h"
#include <ploutus/protobuf/utils.h>

using namespace ploutus::signal::algorithm;
using ploutus::protobuf::market_data_t;

/** 每 tick：bid/ask 量经 calc/pwr 后 add 至 datum_。 */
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

/** post_func 聚合 bid/ask 量窗口。 */
double bd_t::get_val()
{
    assert(is_ready());
    if (datum_.empty())
    {
        return NAN;
    }
    else
    {
        return pwr_(post_(datum_.back().val, datum_.front().val, datum_.get_sum(), datum_.get_size()));
    }
}


//bd always has "shift" as post_func, so keep_extra is alawys 1
bd_t::bd_t(pwr_func_t pwr, post_func_t post, int64_t seconds)
    : pwr_(pwr),
      post_(post),
      datum_(seconds, 1)
{
}
