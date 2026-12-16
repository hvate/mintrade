/*
 * 2026 Hvate
 * All rights reserved.
 *
 * vi_t 实现 — 逐 tick 价格差分写入窗口，可选除以滚动 std。
 */

#include "vi_t.h"
#include "ploutus/protobuf/utils.h"

using ploutus::protobuf::market_data_t;
using namespace ploutus::signal::algorithm;

// 每个 tick：相对上一笔的价格比和取值字段放进 raw_datum_，就绪后把样本标准差放进外层 datum_。
void vi_t::process(const market_data_t& md)
{
    if (!protobuf::is_valid(md)) return;
    
    double ret = 1.0;
    if (!raw_datum_.empty())
    {
        double prev_px = raw_datum_.back().px;
        ret = (prev_px != 0.0) ? (field_func_(md) / prev_px) : 1.0;
    }

    data_t data = { md.timestamps().exchange(), ret, field_func_(md) };
    raw_datum_.add(data);

    if (raw_datum_.is_ready())
    {
        datum_t<>::data_t std_data = { md.timestamps().exchange(), raw_datum_.get_sample_standard_deviation() };
        datum_.add(std_data);
    }
}

// vi 窗口聚合（post_func）。
double vi_t::get_val()
{
    if (datum_.empty())
    {
        return NAN;
    }
    else
    {
        return 10000.0 * post_(datum_.back().val, datum_.front().val, datum_.get_sum(), datum_.get_size());
    }
}

vi_t::vi_t(field_func_t field_func, post_func_t post, size_t keep_extra, uint64_t seconds, uint64_t std_seconds)
  : field_func_(field_func),
    post_(post),
    raw_datum_(std_seconds, 0),
    datum_(seconds, keep_extra)
{
}
