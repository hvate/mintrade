/*
 * 2026 Hvate
 * All rights reserved.
 *
 * do_t 实现 — 持仓量短长窗差分。
 */
#include "do_t.h"
#include <ploutus/protobuf/utils.h>

using namespace ploutus::signal::algorithm;
using ploutus::protobuf::market_data_t;

/** 每 tick：买卖量差或比值（do 因子）入 datum_。 */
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

/** post_func 聚合买卖量差窗口。 */
double do_t::get_val()
{
    assert(is_ready());
    if (datum1_.empty() || datum2_.empty())
    {
        return NAN;
    }
    else
    {
        return pwr_((datum1_.back().val-datum1_.front().val) - (datum2_.back().val-datum2_.front().val)/3);
    }
}

//do is a SHIFT strategy, keep_extra is always 1
do_t::do_t(pwr_func_t pwr, int64_t seconds)
    : pwr_(pwr),
      datum1_(seconds, 1),
      datum2_(seconds*3, 1)
{
}
