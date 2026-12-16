/*
 * 2026 Hvate
 * All rights reserved.
 *
 * wd_t 实现 — 价格与量加权盘口均价的偏离经 mode 聚合。
 */

#include "wd_t.h"
#include "ploutus/protobuf/utils.h"

using ploutus::protobuf::market_data_t;
using namespace ploutus::signal::algorithm;

// 每 tick：加权 depth（wd）中间量入 datum_。
void wd_t::process(const market_data_t& md)
{
    if (!protobuf::is_valid(md)) return;
    
    datum_t<>::data_t data =
    {
        uint64_t(md.timestamps().exchange()), field_func_(md)- (md.ask(0).price() * md.ask(0).volume() + md.bid(0).price() * md.bid(0).volume()) / (md.ask(0).volume() + md.bid(0).volume())
    };
    datum_.add(data);
}

// 加权 depth 窗口 post 输出。
double wd_t::get_val()
{
    if (datum_.empty())
    {
        return NAN;
    }
    else
    {
        return post_(datum_.back().val, datum_.front().val, datum_.get_sum(), datum_.get_size());
    }
}

wd_t::wd_t(field_func_t field_func, post_func_t post, size_t keep_extra, uint64_t seconds)
  : field_func_(field_func),
    post_(post),
    datum_(seconds, keep_extra)
{
}
