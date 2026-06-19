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

/** 每 tick：volume imbalance 与 mid_px 入扩展 datum_。 */
void vi_t::process(const market_data_t& md)
{
    if (!protobuf::is_valid(md))
    {
        return;
    }
    
    double ret = 1.0;
    if (!raw_datum_.empty())
    {
        ret = field_func_(md) / raw_datum_.back().px;
    }

    data_t data = { md.timestamps().exchange(), ret, field_func_(md) };
    //PLOUTUS_LOGD("[vi_t] add data. type {} val {}",
    //                  field_func_(md), ret);
    raw_datum_.add(data);
    //PLOUTUS_LOGD("[vi_t] front {} back {} size {}",
    //                  datum_.front().val, datum_.back().val, datum_.get_size());

    if (raw_datum_.is_ready())
    {
        datum_t<>::data_t std_data = { md.timestamps().exchange(), raw_datum_.get_sample_standard_deviation() };
        //PLOUTUS_LOGD("vi_t add std {}", std_data.val);
        datum_.add(std_data);
        //PLOUTUS_LOGD("vi_t std front {} back {} size {}",
        //                  datum_.front().val, datum_.back().val, datum_.get_size());
    }
}

/** vi 窗口聚合（post_func）。 */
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
