/*
 * 2026 Hvate
 * All rights reserved.
 *
 * ts_t 实现 — 价格变动除以盘口 skew 的归一化序列。
 */
#include "ts_t.h"
#include "ploutus/protobuf/utils.h"

using namespace ploutus::signal::algorithm;
using ploutus::protobuf::market_data_t;

// 每 tick：时间戳差分（turnover/volume 等 field）入 datum_。
void ts_t::process(const market_data_t& md)
{
    if (!protobuf::is_valid(md)) return;
    
    datum_t<>::data_t data = 
    {
        uint64_t(md.timestamps().exchange()),
        field_func_(md)
    };
    datum_.add(data);
    skew_ = (ticksize_ != 0.0) ? std::sqrt(((md.ask(0).price()+md.bid(0).price())/2 - md.bid(0).price()) / ticksize_) : 0.0;
}

// 窗口内首尾 timestamp 差（秒）。
double ts_t::get_val()
{
    assert(is_ready());
    if (datum_.empty())
    {
        return NAN;
    }
    else
    {
        double val = post_(datum_.back().val, datum_.front().val, datum_.get_sum(), datum_.get_size());
        return (skew_ != 0.0) ? pwr_(val/skew_) : 0.0;
    }
}

ts_t::ts_t(field_func_t field_func, pwr_func_t pwr, post_func_t post, size_t keep_extra, int64_t seconds, double ticksize)
  : field_func_(field_func),
    pwr_(pwr),
    post_(post),
    datum_(seconds, keep_extra),
    ticksize_(ticksize),
    skew_(0.5)
{
}
