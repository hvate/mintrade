/*
 * 2026 Hvate
 * All rights reserved.
 *
 * signal_logic — 因子对齐与离散信号生成（regression 各 exec_mode 共用）。
 *
 * update_cmpl_signal*：将 last 快照复制到 cmpl（完成态），供 take_md_logic 与行情同 tick 决策；
 * get_*_signal：基于样本窗口返回 -1/0/+1 方向。详见 utils.h 的样本统计辅助函数。
 */

#ifndef __PLOUTUS_PRICER_STRATEGY_SIGNAL_LOGIC__
#define __PLOUTUS_PRICER_STRATEGY_SIGNAL_LOGIC__

#include "utils.h"

#include <cmath>
#include <string>
#include <vector>

namespace ploutus
{
    namespace pricer
    {
        namespace strategy
        {
            /** 去重复制：lastupdate 未变则跳过。 */
            inline void copy_signal(signal_stat_t& from, signal_stat_t& to, std::string& tag)
            {
                if (to.lastupdate == from.lastupdate)
                {
                    return;
                }

                to.lastupdate = from.lastupdate;
                to.md_time = from.md_time;
                to.local_time = from.local_time;
                to.signal_value = from.signal_value;
                to.raw_value = from.raw_value;
                to.mid_px = from.mid_px;
                PLOUTUS_LOGD("{} [copy_signal] signal_time {} md_time {} local_time {} signal_val {} raw_val {} mid_px {} ", 
                    tag, ploutus::time::nano_to_string(to.lastupdate), ploutus::time::nano_to_string(to.md_time), ploutus::time::nano_to_string(to.local_time), to.signal_value, to.raw_value, to.mid_px);
            }
            
            /**
             * 因子「完成」判定：use_exch_time 时用 exchange 时间推进；
             * 否则 local_time 超过 last 350ms 视为新完成快照。
             * @return 是否更新了 cmpl
             */
            inline bool update_cmpl_signal(uint64_t exch_time, uint64_t local_time, signal_stat_t& last, signal_stat_t& cmpl, bool use_exch_time, std::string& tag)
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

            /** 行情与因子同 exchange/local 时间戳时立即复制（same_tick 分支）。 */
            inline bool update_cmpl_signal_same_tick(uint64_t exch_time, uint64_t local_time, signal_stat_t& last, signal_stat_t& cmpl, bool use_exch_time, std::string& tag)
            {
                if (use_exch_time)
                {
                    if (exch_time == last.lastupdate && last.lastupdate > 0)
                    {
                        copy_signal(last, cmpl, tag);
                        return true;
                    }
                }
                else
                {
                    if (local_time == last.local_time && last.local_time > 0)
                    {
                        copy_signal(last, cmpl, tag);
                        return true;
                    }
                }
                return false;
            }
            
            /** 正负样本均值比生成方向信号；take 为阈值。 */
            inline int64_t get_mean_signal(std::vector<double>& samples, double take, double& pos_mean, double& neg_mean, std::string& tag)
            {
                pos_mean = NAN;
                neg_mean = NAN;
                get_mean_sample(samples, pos_mean, neg_mean, tag);
                double signal_value = 0.0;
                if (pos_mean == 0 || neg_mean == 0)
                {
                    PLOUTUS_LOGE("{} [get_mean_signal] ERROR: pos_mean {} neg_mean {}", tag, pos_mean, neg_mean);
                    return 0;
                }
                if (std::abs(pos_mean) > std::abs(neg_mean))
                {
                    signal_value = std::abs(pos_mean)/std::abs(neg_mean)-1;
                }
                if (std::abs(neg_mean) > std::abs(pos_mean))
                {
                    signal_value = -std::abs(neg_mean)/std::abs(pos_mean)+1;
                }
                PLOUTUS_LOGW("{} [get_mean_signal] pos/neg {}/{} signal_value {} take {}", tag, pos_mean, neg_mean, signal_value, take);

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
            
            /** 价格变动率 (end/start - 1) 与 take 比较得方向。 */
            inline int64_t get_px_signal(double start_px, double end_px, double take, std::string& tag)
            {
                double signal_value = end_px/start_px - 1;
                PLOUTUS_LOGW("{} [get_px_signal] start_px/end_px {}/{} signal_value{} take {}", tag, start_px, end_px, signal_value, take);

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

            /** Top-N 极值样本比 + 趋势/阈值过滤（top_md_logic）。 */
            inline int64_t get_top_signal(std::vector<double>& samples, double take, double& top_pos, double& top_neg, double pos_thresh, double neg_thresh, bool up_trend, bool down_trend, std::string& tag)
            {
                top_pos = NAN;
                top_neg = NAN;
                get_top_sample(samples, 5, top_pos, top_neg, tag);
                if (top_pos == 0 || top_neg == 0)
                {
                    PLOUTUS_LOGE("{} [get_stdsum_sgianl] ERROR: top_pos {} top_neg {}", tag, top_pos, top_neg);
                    return 0;
                }
                PLOUTUS_LOGW("{} [get_top_signal] top_pos/top_neg {}/{} take {} pos_thresh/neg_thresh {}/{} up/down {}/{}", tag, top_pos, top_neg, take, pos_thresh, neg_thresh, up_trend, down_trend);

                if ((std::abs(top_pos/top_neg)-1 > take) && up_trend)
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
            
            /** 标准化 top 样本之和与 take 比较（top_sum_logic）。 */
            inline int64_t get_stdsum_signal(std::vector<double>& samples, double take, double& top_pos, double& top_neg, std::string& tag)
            {
                top_pos = NAN;
                top_neg = NAN;
                get_top_sample_std(samples, 5, top_pos, top_neg, tag);
                double signal_value = 0.0;
                if (top_pos == 0 || top_neg == 0)
                {
                    PLOUTUS_LOGE("{} [get_stdsum_sgianl] ERROR: top_pos {} top_neg {}", tag, top_pos, top_neg);
                    return 0;
                }
                PLOUTUS_LOGW("{} [get_stdsum_signal] top_pos/top_neg {}/{} take {}", tag, top_pos, top_neg, take);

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
                
            /** 标准化 top 极值比 + 趋势过滤（top_std_logic）。 */
            inline int64_t get_std_signal(std::vector<double>& samples, double take, double& top_pos, double& top_neg, double pos_thresh, double neg_thresh, bool up_trend, bool down_trend, std::string& tag)
            {
                top_pos = NAN;
                top_neg = NAN;
                get_top_sample_std(samples, 5, top_pos, top_neg, tag);
                double signal_value = 0.0;
                if (top_pos == 0 || top_neg == 0)
                {
                    PLOUTUS_LOGE("{} [get_std_sgianl] ERROR: top_pos {} top_neg {}", tag, top_pos, top_neg);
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
                PLOUTUS_LOGW("{} [get_std_signal] top_pos/top_neg {}/{} signal_value{} take {}", tag, top_pos, top_neg, signal_value, take);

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

