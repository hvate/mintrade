/*
 * 2026 Hvate
 * All rights reserved.
 *
 * utils — 策略侧行情/样本/K 线辅助函数（header-only）。
 *
 * 供 signal_logic.h、regression_t 各 md_logic 使用：中间价、加权价、
 * 正负样本统计、固定周期 bar 滚动更新等。
 */
#ifndef __PLOUTUS_PRICER_STRATEGY_UTILS__
#define __PLOUTUS_PRICER_STRATEGY_UTILS__

#include "market_stat_t.h"
#include "ploutus/time/utils.h"
#include "types/market_data_t.h"
#include "ploutus/log/logger_t.h"

#include <cmath>
#include <string>
#include <vector>
#include <algorithm>

namespace ploutus
{
    namespace pricer
    {
        namespace strategy
        {
            /* 买卖一均有效（价量 > 0）。 */
            static inline bool is_valid(ploutus::types::market_data_t* md)
            {
                return (md->bid[0].price > 0 && md->ask[0].price > 0 && md->bid[0].volume > 0 && md->ask[0].volume > 0);
            }
            
            /* 有效时用买卖中间价；否则退化为单边价；均无效返回 NAN。 */
            static inline double get_mid_px(ploutus::types::market_data_t* md)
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
                    // 买卖一档都无效：返回 NAN，调用方按没有价格处理
                    return NAN;
                }
            }

            /* 同 is_valid，读一致快照（跨线程读共享行情时先 snapshot()）。 */
            static inline bool is_valid(const ploutus::types::market_snapshot_t& md)
            {
                return (md.bid[0].price > 0 && md.ask[0].price > 0 && md.bid[0].volume > 0 && md.ask[0].volume > 0);
            }

            /* 同 get_mid_px，读一致快照。 */
            static inline double get_mid_px(const ploutus::types::market_snapshot_t& md)
            {
                if (is_valid(md))
                {
                    return (md.bid[0].price + md.ask[0].price) / 2;
                }
                else if (md.bid[0].price > 0 && md.bid[0].volume > 0)
                {
                    return md.bid[0].price;
                }
                else if (md.ask[0].price > 0 && md.ask[0].volume > 0)
                {
                    return md.ask[0].price;
                }
                return NAN;
            }

            /* 从配置向量填充 adjust[5]（不足填 NAN）。 */
            static inline void init_adjust(double (&adjust)[5], std::vector<double>& inputs)
            {
                std::fill_n(adjust, 5, NAN);
                for (unsigned i = 0; i < inputs.size(); i++)
                {
                    if (i >= 5) break;
                    adjust[i] = inputs.at(i);
                }
            }

            /* 从 HH:MM:SS 字符串向量填充日内 checkpoint 纳秒时间（最多 10 个）。 */
            static inline void init_checkpoints(uint64_t (&checkpoints)[10], std::vector<std::string>& inputs)
            {
                std::fill(std::begin(checkpoints), std::end(checkpoints), 0ULL);
                for (unsigned i = 0; i < inputs.size(); i++)
                {
                    if (i >= 10) break;

                    checkpoints[i] = ploutus::time::str2nano(inputs.at(i));
                }
            }

            /* 样本量 > 50 时分别求正/负 signal 均值（缺侧时用极小值占位）。 */
            static inline void get_mean_sample(const std::vector<double>& samples, double& pos_mean, double& neg_mean, const std::string& tag)
            {
                pos_mean = 0.0;
                neg_mean = 0.0;
                int64_t size = samples.size();

                if (size <= 50)
                {
                    PLOUTUS_LOGE("{}[get_mean_sample] not enough sample size {}" , tag, size);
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

                if (pos_size == 0)
                {
                    PLOUTUS_LOGE("{}[get_mean_sample] NO pos signal", tag);
                    pos_mean =  0.00000001;
                }
                else
                {
                    pos_mean = total_pos/pos_size;
                }

                if (neg_size == 0)
                {
                    PLOUTUS_LOGE("{}[get_mean_sample] NO neg signal", tag);
                    neg_mean = -0.000000001;
                }
                else
                {
                    neg_mean = total_neg/neg_size;
                }
                PLOUTUS_LOGW("{}[get_mean_sample] sample_size {} pos_mean {} pos_size {} neg_mean {} neg_size {}",
                tag, samples.size(), pos_mean, pos_size, neg_mean, neg_size);
            }
                                                   
            /* 排序后取 top_size 个最大正样本与最小负样本均值。 */
            static inline void get_top_sample(std::vector<double>& samples, uint64_t top_size, double& top_pos, double& top_neg, const std::string& tag)
            {
                top_pos = 0.0;
                top_neg = 0.0;
                int64_t size = samples.size();

                if (size <= 50*int64_t(top_size))
                {
                    PLOUTUS_LOGE("{}[get_top_sample] not enough sample size {} top_size {}", tag, size, top_size);
                    return;
                }

                std::sort(samples.begin(), samples.end());
                PLOUTUS_LOGW("{}[get_top_sample] sample_size {} top_size {} max {} min {}",
                    tag, size, top_size, samples.at(size-1), samples.at(0));

                for (uint64_t i = 0; i < top_size;i++)
                {
                    top_pos += samples.at(size-1-i);
                    top_neg += samples.at(i);
                    if (samples.at(size-1-i) < 0 || samples.at(i) > 0)
                    {
                        PLOUTUS_LOGE("{}[get_top_sample] not enough pos/neg sample top_size {} top_pos {} top_neg {}",
                            tag, top_size, samples.at(size-1-i), samples.at(i));
                        return;
                    }

                    PLOUTUS_LOGD("{}[get_top_sample] top {} pos {} neg {}", tag, i+1, samples.at(size-1-i), samples.at(i));
                }

                top_pos = top_pos / double(top_size);
                top_neg = top_neg / double(top_size);
            }

            /* 正负样本分别标准化后取 top_size 极值的 z-score 均值。 */
            static inline void get_top_sample_std(std::vector<double>& samples, uint64_t top_size, double& top_pos, double& top_neg, const std::string& tag)
            {
                top_pos = 0.0;
                top_neg = 0.0;

                int64_t sample_size = samples.size();
                if (sample_size <= 50*int64_t(top_size))
                {
                    PLOUTUS_LOGE("{}[get_top_sample] not enough sample size {} top_size {}", tag, sample_size, top_size);
                    return;
                }
                
                double pos_sum = 0.0;
                double neg_sum = 0.0;
                int64_t pos_count = 0;
                int64_t neg_count = 0;
                std::vector<double> pos_signal;
                std::vector<double> neg_signal;

                for (auto& sig_val : samples)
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

                if (pos_count < int64_t(top_size)*50 || neg_count < int64_t(top_size)*50)
                {
                    PLOUTUS_LOGE("{}[get_top_sample] not enough pos/neg sample top_size {} pos_count {} neg_count {}",
                        tag, top_size, pos_count, neg_count);
                    return;
                }
                double pos_mean = pos_sum/pos_count;
                double neg_mean = neg_sum/neg_count;

                double sum = 0.0;
                for (auto& pos_val : pos_signal)
                {
                    sum += (pos_val-pos_mean)*(pos_val-pos_mean);
                }

                double pos_std = std::sqrt(sum/(pos_signal.size()-1));

                sum = 0.0;
                for (auto& neg_val : neg_signal)
                {
                    sum += (neg_val-neg_mean)*(neg_val-neg_mean);
                }

                double neg_std = std::sqrt(sum/(neg_signal.size()-1));
                PLOUTUS_LOGE("{}[get_top_sample_std] sample_size {} pos_count {}" 
                    "pos_mean {} pos_std {} neg_count {} neg_mean {} neg_std {}",
                    tag, samples.size(), pos_count, pos_mean, pos_std, neg_count, neg_mean, neg_std);

                std::sort(pos_signal.begin(), pos_signal.end());
                std::sort(neg_signal.begin(), neg_signal.end());

                int64_t size = pos_signal.size();
                for (uint64_t i = 0; i < top_size; i++)
                {
                    double raw_pos = pos_signal.at(size-1-i);
                    top_pos += (raw_pos-pos_mean)/pos_std;
                    double raw_neg = neg_signal.at(i);
                    top_neg += (raw_neg-neg_mean)/neg_std;
                    PLOUTUS_LOGD("{}[get_top_sample_std] top {} pos {} {} neg {} {}", tag, i+1, raw_pos, (raw_pos-pos_mean)/pos_std, raw_neg, (raw_neg-neg_mean)/neg_std);
                }

                top_pos = top_pos / double(top_size);
                top_neg = top_neg / double(top_size);
            }
            
            /* 价差 > 1 tick 用中间价，否则按量加权（take/fast 定价）。 */
            static inline double get_weighted_px(ploutus::types::market_data_t* md, double ticksize)
            {
                double bp = md->bid[0].price;
                double ap = md->ask[0].price;
                double bv = md->bid[0].volume;
                double av = md->ask[0].volume;
                                            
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

            /*
             * 按 bar_size（秒）滚动更新 bar_data；新 bar 闭合时返回 true。
             * stime 为首个 bar 的日内起始偏移。
             */
            static inline bool update_bar_data(std::vector<bar_t>& bar_data, uint64_t stime, uint64_t bar_size, ploutus::types::market_data_t* md)
            {
                uint64_t volume = md->volume;
                double lastprice = md->lastprice;
                uint64_t md_time = ploutus::time::nano_in_day(uint64_t(md->timestamps.exchange));

                if (md_time < stime) return false;

                uint64_t last = (bar_data.empty() ? 0L : bar_data.back().etime);
                // 还在当前 bar 内：更新它
                if (md_time <= last)
                {
                    bar_data.back().last_px = lastprice;
                    bar_data.back().high_px = std::max(bar_data.back().high_px, lastprice);
                    bar_data.back().low_px = std::min(bar_data.back().low_px, lastprice);
                    bar_data.back().evolume = volume;
                    return false;
                }

                uint64_t bar_etime = std::max(stime + bar_size * ploutus::time::sec_to_nano, last);
                // 开新 bar：找出行情时刻所在 bar 的结束时刻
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

