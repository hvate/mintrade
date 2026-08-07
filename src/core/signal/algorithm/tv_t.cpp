/*
 * 2026 Hvate
 * All rights reserved.
 *
 * tv_t 实现 — 累积成交方向权重，get_val 用 tv_pwr 算 sqrt(v1/v2)。
 */

#include "tv_t.h"
#include "ploutus/protobuf/utils.h"

using ploutus::protobuf::market_data_t;
using namespace ploutus::signal::algorithm;

/** 每 tick：累积 turnover/volume 方向权重 cum_val1/2。 */
void tv_t::process(const market_data_t& md)
{
    if (!protobuf::is_valid(md))
    {
        return;
    }
    
    double mid_px = (md.bid(0).price() + md.ask(0).price()) / 2;
    data_t data =
    {
        uint64_t(md.timestamps().exchange()),
        0.0,
        0.0,
        mid_px,
        0.0,
        0.0,
        md.turnover(),
        static_cast<double>(md.volume())
    };
    double avg_px = 0.0;
    double vol_diff = 0.0;
    double turnover_diff = 0.0;
    double previous_mid_px = 0.0;
    
    if (!datum_.empty())
    {
        data.cum_val1 = datum_.back().cum_val1;
        data.cum_val2 = datum_.back().cum_val2;
        previous_mid_px = datum_.back().mid_px;
        turnover_diff = data.turnover - datum_.back().turnover;
        vol_diff = data.volume - datum_.back().volume;
	    if (vol_diff > 0)
	    {
	        avg_px = turnover_diff / (vol_diff * multiplier_);
	    }
	    else
	    {
	        avg_px = previous_mid_px;
	    }
    }
    /*
    PLOUTUS_LOGD("[tv_t] last {} mid_px {} previous_mid_px {} avg_px {}",
                      md.lastprice(), mid_px, previous_mid_px, avg_px);
    */
    auto weight = weight_func_(md.lastprice(), avg_px, previous_mid_px, vol_diff); 
    data.cum_val1 += weight.first;
    data.cum_val2 += weight.second;
    data.val1 = weight.first;
    data.val2 = weight.second;

    /*
    PLOUTUS_LOGD("[tv_t] weight.1 {} weight.2 {} tv.cum_va1 {} tv.cum_val2 {} tv.turnover {} tv.volume {}",
                      weight.first, weight.second,
                      data.cum_val1, data.cum_val2,
                      data.turnover, data.volume);
    */
    datum_.add(data);
    /*
    PLOUTUS_LOGD("[tv_t] bc1 {} fc1 {} v1 {}",
                      datum_.back().cum_val1, datum_.front().cum_val1, datum_.front().val1);
    PLOUTUS_LOGD("[tv_t] bc2 {} fc2 {} v2 {}",
                      datum_.back().cum_val2, datum_.front().cum_val2, datum_.front().val2);
    */
}

/** sqrt(cum_val1/cum_val2) 经 tv_pwr 变换。 */
double tv_t::get_val()
{
    assert(is_ready());
    if (datum_.empty())
    {
        return NAN;
    }
    double v1 = datum_.back().cum_val1 - datum_.front().cum_val1 + datum_.front().val1;
    double v2 = datum_.back().cum_val2 - datum_.front().cum_val2 + datum_.front().val2;
    return tv_pwr_(v1, v2, ticksize_);
}

tv_t::tv_t(
        weight_func_t weight_func,
        tv_pwr_func_t tv_pwr,
        uint64_t seconds,
        double multiplier,
        double ticksize)
          : weight_func_(weight_func),
            tv_pwr_(tv_pwr),
            multiplier_(multiplier),
            ticksize_(ticksize),
            datum_(seconds, 0, datum_t<data_t>::zero_valfunc)
{
}

