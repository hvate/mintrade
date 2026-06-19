/*
 * 2026 Hvate
 * All rights reserved.
 *
 * bv_t 实现 — process 计算 spread tick 与 calc/pwr 中间量，get_val 经 post_func 聚合窗口。
 */

#include "bv_t.h"
#include "ploutus/protobuf/utils.h"

using ploutus::protobuf::market_data_t;
using namespace ploutus::signal::algorithm;

/** 每 tick：spread tick 与 calc/pwr 中间量入 datum_，就绪后 post_func 聚合。 */
void bv_t::process(const market_data_t &md)
{
    if (!protobuf::is_valid(md))
    {
        return;
    }
    
    double tick = std::sqrt((md.ask(0).price()-md.bid(0).price()) / ticksize_);
    datum_t<>::data_t data = 
    {
        uint64_t(md.timestamps().exchange()),
        pwr_(calc_(md.bid(0).volume(), md.ask(0).volume(), tick))
    };
    //PLOUTUS_LOGD("[bv_t] add {} bv1 {} av1 {}",
    //                  data.val, int(md.bid(0).volume()), int(md.ask(0).volume()));
    datum_.add(data);
    //PLOUTUS_LOGD("[bv_t] sum {} size {} front {} back {}",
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
        return post_(datum_.back().val, datum_.front().val, datum_.get_sum(), datum_.get_size());
    }
}

bv_t::bv_t(calc_func_t calc, pwr_func_t pwr, post_func_t post, size_t keep_extra, int64_t seconds, double ticksize)
    : calc_(calc),
      pwr_(pwr),
      post_(post),
      ticksize_(ticksize),
      datum_(seconds, keep_extra)
{
}
