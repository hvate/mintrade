/* 2016 Ping Xu
 * All rights reserved.
 */
#include "tv_t.h"
#include "protobuf/market_data_t.pb.h"
#include "../../log/logger_t.h"
#include "../../protobuf/utils.h"
#include <cmath>

using namespace ploutus::signal::algorithm;
using ploutus::protobuf::market_data_t;
using ploutus::log::logger_t;

void tv_t::process(const market_data_t &md)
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
    double turnover_diff = 0.0;
    double vol_diff = 0.0;
    double previous_mid_px = 0.0;
    double avg_px = 0.0;
    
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
    logger_t::verbose("[tv_t] last {} mid_px {} previous_mid_px {} avg_px {}",
                      md.lastprice(), mid_px, previous_mid_px, avg_px);
    */
    auto weight = weight_func_(md.lastprice(), avg_px, previous_mid_px, vol_diff); 
    data.cum_val1 += weight.first;
    data.cum_val2 += weight.second;
    data.val1 = weight.first;
    data.val2 = weight.second;

    /*
    logger_t::verbose("[tv_t] weight.1 {} weight.2 {} tv.cum_va1 {} tv.cum_val2 {} tv.turnover {} tv.volume {}",
                      weight.first, weight.second,
                      data.cum_val1, data.cum_val2,
                      data.turnover, data.volume);
    */
    datum_.add(data);
    /*
    logger_t::verbose("[tv_t] bc1 {} fc1 {} v1 {}",
                      datum_.back().cum_val1, datum_.front().cum_val1, datum_.front().val1);
    logger_t::verbose("[tv_t] bc2 {} fc2 {} v2 {}",
                      datum_.back().cum_val2, datum_.front().cum_val2, datum_.front().val2);
    */
}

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
        double ticksize):
weight_func_(weight_func),
tv_pwr_(tv_pwr),
multiplier_(multiplier),
ticksize_(ticksize),
datum_(seconds, 0, datum_t<data_t>::zero_valfunc)
{
}

