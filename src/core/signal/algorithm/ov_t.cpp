/*
 * 2026 Hvate
 * All rights reserved.
 *
 * ov_t 实现 — 持仓量变化与成交量变化的窗口比值。
 */
#include "ov_t.h"
#include "ploutus/protobuf/utils.h"

using namespace ploutus::signal::algorithm;
using ploutus::protobuf::market_data_t;

// 每个 tick：持仓量和成交量分别放进各自的窗口。
void ov_t::process(const market_data_t& md)
{
    if (!protobuf::is_valid(md)) return;
    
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

// OI/volume 窗口 post 聚合。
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

// ov 是 SHIFT 类信号，keep_extra 恒为 1
ov_t::ov_t(int64_t seconds)
  : datum1_(seconds, 1), datum2_(seconds * 3, 1)
{
}
