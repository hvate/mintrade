/*
 * Copyright 2017 Yan Yun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Ping Xu
 */
#ifndef __PLOUTUS_PRICER_STRATEGY_UTILS__
#define __PLOUTUS_PRICER_STRATEGY_UTILS__

#include "market_stat_t.h"
#include "../../signal/market_data_t.h"
#include "../../time/utils.h"
#include "../../log/logger_t.h"
#include <cmath>
#include <iostream>

using ploutus::log::logger_t;
using ploutus::time::str2nano;

namespace ploutus
{
    namespace pricer
    {
        namespace strategy
        {
            static inline bool is_valid(ploutus::signal::market_data_t * md)
            {
                return (md->bid[0].price > 0 && md->ask[0].price > 0
                        && md->bid[0].volume > 0 && md->ask[0].volume > 0);
            }
            
            static inline double get_mid_px(ploutus::signal::market_data_t * md)
            {
                if (is_valid(md))
                {
                    return (md->bid[0].price + md->ask[0].price)/2;
                }
                else if (md->bid[0].price > 0 && md->bid[0].volume > 0)
                {
                    return md->bid[0].price;
                }
                else if (md->ask[0].price > 0 && md->ask[0].volume > 0)
                {
                    return md->ask[0].price;
                }
                else
                {
                    // should be an error
                    return NAN;
                }
            }

            static inline void init_adjust(
                double (&adjust)[5],
                std::vector<double> & inputs)
            {
                adjust[0] = NAN;
                adjust[1] = NAN;
                adjust[2] = NAN;
                adjust[3] = NAN;
                adjust[4] = NAN;
                for (unsigned i=0; i<inputs.size(); i++)
                {
                    if (i>=5)
                    {
                        break;
                    }
                    adjust[i] = inputs.at(i);
                }
            }

            static inline void init_checkpoints(
                uint64_t (&checkpoints)[10],
                std::vector<std::string> & inputs)
            {
                checkpoints[0] = 0L;
                checkpoints[1] = 0L;
                checkpoints[2] = 0L;
                checkpoints[3] = 0L;
                checkpoints[4] = 0L;
                checkpoints[5] = 0L;
                checkpoints[6] = 0L;
                checkpoints[7] = 0L;
                checkpoints[8] = 0L;
                checkpoints[9] = 0L;
                for (unsigned i=0; i<inputs.size(); i++)
                {
                    if (i>=10)
                    {
                        break;
                    }
                    checkpoints[i] = str2nano(inputs.at(i));
                }
            }

            static inline void get_mean_sample(
                std::vector<double> & samples,
                double & pos_mean,
                double & neg_mean,
                std::string & tag)
            {
                pos_mean = 0.0;
                neg_mean = 0.0;

                int64_t size = samples.size();
                if (size <= 50)
                {
                    logger_t::erro("{} [get_mean_sample] not enough sample "
                                   "size {}" ,
                                   tag, size);
                    return;
                }

                int64_t pos_size = 0;
                int64_t neg_size = 0;
                double total_pos = 0.0;
                double total_neg = 0.0;
                for (auto signal_value : samples)
                {
                    if (signal_value > 0)
                    {
                        total_pos += signal_value;
                        pos_size += 1;
                    }
                    else
                    {
                        total_neg += signal_value;
                        neg_size += 1;
                    }
                }
                if (pos_size==0)
                {
                    logger_t::erro("{} [get_mean_sample] NO pos signal", tag);
                    pos_mean =  0.00000001;
                }
                else
                {
                    pos_mean = total_pos/pos_size;
                }
                if (neg_size==0)
                {
                    logger_t::erro("{} [get_mean_sample] NO neg signal", tag);
                    neg_mean = -0.000000001;
                }
                else
                {
                    neg_mean = total_neg/neg_size;
                }
                logger_t::warn("{} [get_mean_sample] sample_size {} "
                               "pos_mean {} pos_size {} "
                               "neg_mean {} neg_size {}",
                               tag, samples.size(),
                               pos_mean, pos_size,
                               neg_mean, neg_size);
            }
                                                   
            static inline void get_top_sample(
                std::vector<double> & samples,
                uint64_t top_size,
                double & top_pos,
                double & top_neg,
                std::string & tag)
            {
                top_pos = 0.0;
                top_neg = 0.0;
                
                int64_t size = samples.size();
                if (size <= 50*int64_t(top_size))
                {
                    logger_t::erro("{} [get_top_sample] not enough sample "
                                   "size {} top_size {}",
                                   tag, size, top_size);
                    return;
                }
                std::sort(samples.begin(), samples.end());
                logger_t::warn("{} [get_top_sample] sample_size {} top_size {} max {} min {}",
                               tag, size, top_size,
                               samples.at(size-1), samples.at(0));

                for (uint64_t i=0;i<top_size;i++)
                {
                    top_pos += samples.at(size-1-i);
                    top_neg += samples.at(i);
                    if (samples.at(size-1-i)<0 || samples.at(i) >0)
                    {
                        logger_t::erro("{} [get_top_sample] not enough pos/neg sample "
                                       "top_size {} top_pos {} top_neg {}",
                                       tag, top_size, samples.at(size-1-i), samples.at(i));
                        return;
                    }
                    logger_t::verbose("{} [get_top_sample] top {} pos {} neg {}",
                                      tag, i+1, samples.at(size-1-i), samples.at(i));
                }
                top_pos = top_pos / double(top_size);
                top_neg = top_neg / double(top_size);
            }

            static inline void get_top_sample_std(
                std::vector<double> & samples,
                uint64_t top_size,
                double & top_pos,
                double & top_neg,
                std::string & tag)
            {
                top_pos = 0.0;
                top_neg = 0.0;

                int64_t sample_size = samples.size();
                if (sample_size <= 50*int64_t(top_size))
                {
                    logger_t::erro("{} [get_top_sample] not enough sample "
                                   "size {} top_size {}",
                                   tag, sample_size, top_size);
                    return;
                }
                
                std::vector<double> pos_signal;
                std::vector<double> neg_signal;
                double pos_sum = 0.0;
                int64_t pos_count = 0;
                double neg_sum = 0.0;
                int64_t neg_count = 0;

                for (auto & sig_val : samples)
                {
                    if (sig_val > 0)
                    {
                        pos_count++;
                        pos_sum += sig_val;
                        pos_signal.push_back(sig_val);
                    }

                    if (sig_val < 0)
                    {
                        neg_count++;
                        neg_sum += sig_val;
                        neg_signal.push_back(sig_val);
                    }
                }
                if (pos_count<int64_t(top_size)*50 || neg_count < int64_t(top_size)*50)
                {
                    logger_t::erro("{} [get_top_sample] not enough pos/neg sample "
                                   "top_size {} pos_count {} neg_count {}",
                                   tag, top_size, pos_count, neg_count);
                    return;
                }
                double pos_mean = pos_sum/pos_count;
                double neg_mean = neg_sum/neg_count;

                double sum = 0.0;
                for (auto & pos_val : pos_signal)
                {
                    sum += (pos_val-pos_mean)*(pos_val-pos_mean);
                }
                double pos_std = std::sqrt(sum/(pos_signal.size()-1));

                sum = 0.0;
                for (auto & neg_val : neg_signal)
                {
                    sum += (neg_val-neg_mean)*(neg_val-neg_mean);
                }
                double neg_std = std::sqrt(sum/(neg_signal.size()-1));
                logger_t::erro("{} [get_top_sample_std] sample_size {} pos_count {} pos_mean {} pos_std {} "
                               "neg_count {} neg_mean {} neg_std {}",
                               tag, samples.size(), pos_count, pos_mean, pos_std,
                               neg_count, neg_mean, neg_std);
                std::sort(pos_signal.begin(), pos_signal.end());
                std::sort(neg_signal.begin(), neg_signal.end());
                int64_t size = pos_signal.size();
                for (uint64_t i=0;i<top_size;i++)
                {
                    double raw_pos = pos_signal.at(size-1-i);
                    top_pos += (raw_pos-pos_mean)/pos_std;
                    double raw_neg = neg_signal.at(i);
                    top_neg += (raw_neg-neg_mean)/neg_std;
                    logger_t::verbose("{} [get_top_sample_std] top {} "
                                      "pos {} {} neg {} {}",
                                      tag, i+1,
                                      raw_pos, (raw_pos-pos_mean)/pos_std,
                                      raw_neg, (raw_neg-neg_mean)/neg_std);
                }
                top_pos = top_pos / double(top_size);
                top_neg = top_neg / double(top_size);
            }
            
            static inline double get_weighted_px(ploutus::signal::market_data_t * md, double ticksize)
            {
                double bv = md->bid[0].volume;
                double av = md->ask[0].volume;
                double bp = md->bid[0].price;
                double ap = md->ask[0].price;
                                            
                if (is_valid(md))
                {
                    if (round((ap-bp)/ticksize) > 1)
                    {
                        return (ap+bp)/2;
                    }
                    else
                    {
                        return (bp*av+ap*bv)/(av+bv);
                    }
                }
                else
                {
                    return NAN;
                }
            }

            static inline bool update_bar_data(std::vector<bar_t> & bar_data,
                                               uint64_t stime,
                                               uint64_t bar_size,
                                               ploutus::signal::market_data_t * md)
            {
                uint64_t md_time = ploutus::time::nano_in_day(uint64_t(md->timestamps.exchange));
                double lastprice = md->lastprice;
                uint64_t volume = md->volume;
                if (md_time < stime)
                {
                    return false;
                }
                uint64_t last = (bar_data.empty() ? 0L : bar_data.back().etime);
                //update current bar
                if (md_time <= last)
                {
                    bar_data.back().last_px = lastprice;
                    bar_data.back().high_px = std::max(bar_data.back().high_px, lastprice);
                    bar_data.back().low_px = std::min(bar_data.back().low_px, lastprice);
                    bar_data.back().evolume = volume;
                    return false;
                }

                uint64_t bar_etime = std::max(stime + bar_size * ploutus::time::sec_to_nano, last);
                //new bar
                while (md_time > bar_etime)
                {
                    bar_etime += bar_size * ploutus::time::sec_to_nano;
                }
                uint64_t bar_stime = bar_etime - bar_size * ploutus::time::sec_to_nano;
                bar_t bar = {bar_stime, bar_etime, lastprice, lastprice, lastprice, lastprice, volume, volume};
                bar_data.push_back(bar);
                return true;
            }
            
        }
    }
}


#endif

