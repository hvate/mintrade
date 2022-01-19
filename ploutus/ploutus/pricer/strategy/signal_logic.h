/*
 * Copyright 2017 Yan Yun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Ping Xu
 */
#ifndef __PLOUTUS_PRICER_STRATEGY_SIGNAL_LOGIC__
#define __PLOUTUS_PRICER_STRATEGY_SIGNAL_LOGIC__

#include "market_stat_t.h"
#include "utils.h"
#include "../../signal/market_data_t.h"
#include "../../time/utils.h"
#include "../../log/logger_t.h"
#include <cmath>
#include <iostream>

using ploutus::log::logger_t;
using ploutus::time::nano_to_string;

namespace ploutus
{
    namespace pricer
    {
        namespace strategy
        {
            static void copy_signal(signal_stat_t & from, signal_stat_t & to, std::string & tag)
            {
                if (to.lastupdate==from.lastupdate)
                {
                    return;
                }
                to.lastupdate = from.lastupdate;
                to.md_time = from.md_time;
                to.local_time = from.local_time;
                to.signal_value = from.signal_value;
                to.raw_value = from.raw_value;
                to.mid_px = from.mid_px;
                logger_t::verbose("{} [copy_signal] signal_time {} "
                                  "md_time {} local_time {} "
                                  "signal_val {} raw_val {} mid_px {} ",
                                  tag, nano_to_string(to.lastupdate),
                                  nano_to_string(to.md_time),
                                  nano_to_string(to.local_time),
                                  to.signal_value, to.raw_value, to.mid_px);
            }
            
            static bool update_cmpl_signal(
                uint64_t exch_time,
                uint64_t local_time,
                signal_stat_t & last,
                signal_stat_t & cmpl,
                bool use_exch_time,
                std::string & tag)
            {
                if (use_exch_time)
                {
                    if (exch_time > last.lastupdate)
                    {
                        copy_signal(last, cmpl, tag);
                        return true;
                    }
                }
                else
                {
                    if (local_time > last.local_time + 350000000)
                    {
                        copy_signal(last, cmpl, tag);
                        return true;
                    }
                }
                return false;
            }
            
            static inline int64_t get_mean_signal(
                std::vector<double> & samples,
                double take,
                double & pos_mean,
                double & neg_mean,
                std::string & tag)
            {
                pos_mean = NAN;
                neg_mean = NAN;
                get_mean_sample(samples, pos_mean, neg_mean, tag);
                double signal_value = 0.0;
                if (pos_mean==0 || neg_mean ==0)
                {
                    logger_t::erro("{} [get_mean_signal] ERROR: pos_mean {} neg_mean {}",
                                   tag, pos_mean, neg_mean);
                    return 0;
                }
                if (std::abs(pos_mean)>std::abs(neg_mean))
                {
                    signal_value = std::abs(pos_mean)/std::abs(neg_mean)-1;
                }
                if (std::abs(neg_mean)>std::abs(pos_mean))
                {
                    signal_value = -std::abs(neg_mean)/std::abs(pos_mean)+1;
                }

                logger_t::warn("{} [get_mean_signal] pos/neg {}/{} "
                               "signal_value {} take {}",
                               tag, pos_mean, neg_mean,
                               signal_value, take);

                if (signal_value > take)
                {
                    return 1;
                }
                else if (signal_value < -take)
                {
                    return -1;
                }
                else
                {
                    return 0;
                }
            }
            
            static inline int64_t get_px_signal(
                double start_px,
                double end_px,
                double take,
                std::string & tag)
            {
                double signal_value = end_px/start_px - 1;
                logger_t::warn("{} [get_px_signal] start_px/end_px {}/{} "
                               "signal_value{} take {}",
                               tag, start_px, end_px, signal_value, take);

                if (signal_value > take)
                {
                    return 1;
                }
                else if (signal_value < -take)
                {
                    return -1;
                }
                else
                {
                    return 0;
                }
            }

            static inline int64_t get_top_signal(
                std::vector<double> & samples,
                double take,
                double & top_pos,
                double & top_neg,
                double pos_thresh,
                double neg_thresh,
                bool up_trend,
                bool down_trend,
                std::string & tag)
            {
                top_pos = NAN;
                top_neg = NAN;
                get_top_sample(samples, 5, top_pos, top_neg, tag);
                if (top_pos==0 || top_neg ==0)
                {
                    logger_t::erro("{} [get_stdsum_sgianl] ERROR: top_pos {} top_neg {}",
                                   tag, top_pos, top_neg);
                    return 0;
                }
                logger_t::warn("{} [get_top_signal] top_pos/top_neg {}/{} take {} "
                               "pos_thresh/neg_thresh {}/{} up/down {}/{}",
                               tag, top_pos, top_neg, take,
                               pos_thresh, neg_thresh, up_trend, down_trend);

                if ((std::abs(top_pos/top_neg)-1> take) && up_trend)
                {
                    if (top_pos > pos_thresh)
                    {
                        return 1;
                    }
                }
                else if ((std::abs(top_pos/top_neg)-1 < -take) && down_trend)
                {
                    if (top_neg < neg_thresh)
                    {
                        return -1;
                    }
                }
                return 0;
            }
            
            static inline int64_t get_stdsum_signal(
                std::vector<double> & samples,
                double take,
                double & top_pos,
                double & top_neg,
                std::string & tag)
            {
                top_pos = NAN;
                top_neg = NAN;
                get_top_sample_std(samples, 5, top_pos, top_neg, tag);
                double signal_value = 0.0;
                if (top_pos==0 || top_neg ==0)
                {
                    logger_t::erro("{} [get_stdsum_sgianl] ERROR: top_pos {} top_neg {}",
                                   tag, top_pos, top_neg);
                    return 0;
                }
                logger_t::warn("{} [get_stdsum_signal] top_pos/top_neg {}/{} "
                               "take {}",
                               tag, top_pos, top_neg, take);
                if (top_pos+top_neg > take)
                {
                    return 1;
                }
                else if (top_pos+top_neg < -take)
                {
                    return -1;
                }
                return 0;
            }
                
            static inline int64_t get_std_signal(
                std::vector<double> & samples,
                double take,
                double & top_pos,
                double & top_neg,
                double pos_thresh,
                double neg_thresh,
                bool up_trend,
                bool down_trend,
                std::string & tag)
            {
                top_pos = NAN;
                top_neg = NAN;
                get_top_sample_std(samples, 5, top_pos, top_neg, tag);
                double signal_value = 0.0;
                if (top_pos==0 || top_neg ==0)
                {
                    logger_t::erro("{} [get_std_sgianl] ERROR: top_pos {} top_neg {}",
                                   tag, top_pos, top_neg);
                    return 0;
                }
                if (std::abs(top_pos)>std::abs(top_neg) && std::abs(top_pos) > 2)
                {
                    signal_value = std::abs(top_pos)/std::abs(top_neg)-1;
                }
                if (std::abs(top_neg)>std::abs(top_pos) && std::abs(top_neg) > 2)
                {
                    signal_value = -std::abs(top_neg)/std::abs(top_pos)+1;
                }
                logger_t::warn("{} [get_std_signal] top_pos/top_neg {}/{} "
                               "signal_value{} take {}",
                               tag, top_pos, top_neg, signal_value, take);
                if (signal_value > take && up_trend)
                {
                    if (top_pos > pos_thresh)
                    {
                        return 1;
                    }
                }
                else if (signal_value < -take && down_trend)
                {
                    if (top_neg < neg_thresh)
                    {
                        return -1;
                    }
                }
                return 0;
            }       
        }
    }
}


#endif

