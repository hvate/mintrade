/*
 * 2026 Hvate
 * All rights reserved.
 *
 * dv_t 实现 — 双窗口成交量差分比（短窗/长窗 volume 增量之比）。
 *
 * 链路：calc_t PUB_MKT → process 双 datum add → SHIFT(keep_extra=1) → get_val 比值。
 * 长窗 len×3、短窗 len；分母为 0 时返回 NAN。
 */
#include "dv_t.h"
#include <ploutus/protobuf/utils.h>

using namespace ploutus::signal::algorithm;
using ploutus::protobuf::market_data_t;

// 每 tick 向 datum1_/datum2_ 写入 {exchange_time, volume}。
void dv_t::process(const market_data_t& md)
{
    if (!protobuf::is_valid(md)) return;
    
    datum_t<>::data_t data = 
    {
        uint64_t(md.timestamps().exchange()),
        double(md.volume())
    };
    datum1_.add(data);
    datum2_.add(data);
}

// 短窗增量 / 长窗增量；长窗无增量时 NAN。
double dv_t::get_val()
{
    assert(is_ready());
    if (datum2_.empty() || datum1_.empty())
    {
        return NAN;
    }
    else if (datum2_.back().val > datum2_.front().val)
    {
        return (datum1_.back().val-datum1_.front().val) / (datum2_.back().val-datum2_.front().val);
    }
    else
    {
        return NAN;
    }
}

// dv 是 SHIFT 类信号，keep_extra 恒为 1
dv_t::dv_t(int64_t seconds)
  : datum1_(seconds, 1),
    datum2_(seconds*3, 1)
{
}
