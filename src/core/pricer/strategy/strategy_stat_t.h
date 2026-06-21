/*
 * 2026 Hvate
 * All rights reserved.
 *
 * strategy_stat_t — 策略级汇总统计（PnL、成交笔数、信号极值等），供回测报告与 show_status 输出。
 */

#ifndef __PLOUTUS_PRICER_STRATEGY_STRATEGY_STAT_T__
#define __PLOUTUS_PRICER_STRATEGY_STRATEGY_STAT_T__

#include "ploutus/time/clock_range_t.h"

#include <cmath>
#include <string>
#include <vector>

namespace ploutus
{
    namespace pricer
    {
        namespace strategy
        {
            struct strategy_stat_t
            {
                std::string strategy_name;
                std::string tradingday;
                double threshold_take;
                double threshold_low_take;
                uint64_t threshold_size;
                double threshold_max_loss;
                double threshold_unrealized_max_loss;
                double stop_loss;
                double take_profit;
                double big_sig_pos = NAN;
                double big_sig_neg = NAN;
                	            double big_sig_pos_multiplier = NAN;
                	            double big_sig_neg_multiplier = NAN;
                
                bool flag_mkt_ready;           // 行情 ACK 就绪 latch
                uint64_t flag_sig_ready;       // 因子就绪位掩码（与订阅因子数对应）

                std::string symbol;
                std::string contract;
                double max_price;
                double min_price;
                double ticksize;
                double multiplier;
                double soft_alert;
                double hard_alert;

                bool weighted_px;
                bool big_sig_ready;
                std::vector<double> open_sig_values;
                enum
                {
                    SAME_TICK_PATS = 0,
                    SAME_TICK_TAKER = 1,
                    NEXT_TICK_MR = 2,
                    NEXT_TICK_MR_BIG_SIG = 3,
                    NEXT_TICK_SWING = 4,
                    EARLY_NEXT_TICK_MR = 5,
                    NEXT_TICK_SWING_SELF = 6,
                    NEXT_TICK_MR_BIG_SIG_SELF = 7
                } pricer_type;
                    
                enum
                {
                    DELTA  = 0,
                    RETURN = 1
                } model_type;
                    
                enum
                {
                    INIT           = 0,
                    READY          = 1,
                    TRADING        = 2,
                    PSEUDO_TRADING = 3,
                    STOPPED        = 4,
                } trading_status;

                enum
                {
                    BEFORE_OPEN = 0,
                    TRADING_HOUR = 1,
                    CLOSE_TIME = 2,
                    AFTER_CLOSE = 3
                } time_status;
                    
                enum
                {
                    NORMAL = 0,
                    SOFT_ALERT = 1,
                    HARD_ALERT = 2,
                    HIT_LIMIT = 3,
                    NO_MAX_MIN = 4
                } mkt_status;

                enum
                {
                    LIMIT = 0,
                    AG_LIMIT = 1,
                    MARKET = 2,
                    GFD_LIMIT = 3
                } exec_mode;

                                        uint64_t resume_time;          // 恢复交易时刻（纳秒）
                                        uint64_t freeze_seconds;       // 冻结发单持续秒数
                                        uint64_t flat_seconds;         // 平仓阶段最长等待秒数
                                        uint64_t delay_milliseconds;   // 策略侧人为延迟（压测用）
                                        time::clock_range_t clock_range;
                                        std::vector<time::clock_range_t> trading_hours;
            };
        }
    }
}

#endif
