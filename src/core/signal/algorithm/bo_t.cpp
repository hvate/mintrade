/*
 * 2026 Hvate
 * All rights reserved.
 *
 * bo_t 实现 — 价差 tick 归一化后 SHIFT/AVG 输出。
 */
#include "bo_t.h"
#include "ploutus/protobuf/utils.h"

using namespace ploutus::signal::algorithm;
using ploutus::protobuf::market_data_t;

// 每个 tick：买卖价差 / ticksize 放进滚动窗口 datum_。
void bo_t::process(const market_data_t& md)
{
    if (!protobuf::is_valid(md)) return;
    
    datum_t<>::data_t data = 
    {
        uint64_t(md.timestamps().exchange()),
        (ticksize_ != 0.0) ? ((md.ask(0).price() - md.bid(0).price()) / ticksize_) : 0.0
    };
    datum_.add(data);
}

// post_func 聚合窗口（SHIFT 首尾差 / AVG 均值等，见 factory mode）。
double bo_t::get_val()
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

bo_t::bo_t(post_func_t post, size_t keep_extra, int64_t seconds, double ticksize)
  : post_(post),
    datum_(seconds, keep_extra),
    ticksize_(ticksize)
{
}
