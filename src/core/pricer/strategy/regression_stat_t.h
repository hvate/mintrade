/*
 * 2026 Hvate
 * All rights reserved.
 *
 * regression_stat_t — regression_t 运行时状态：交易/行情/时段枚举、信号就绪计数、bigsig 阈值等。
 *
 * 与 strategy_stat_t（持久化统计）分离；各 exec_mode 的 param_ 存在 regression_t::param_t 联合体中。
 */
#ifndef __PLOUTUS_PRICER_STRATEGY_REGRESSION_STAT_T__
#define __PLOUTUS_PRICER_STRATEGY_REGRESSION_STAT_T__

#include "market_stat_t.h"
#include <vector>

namespace ploutus
{
    namespace pricer
    {
        namespace strategy
        {
            struct symbol_info_t
            {
                std::string symbol;
                std::string contract;
                double max_price;
                double min_price;
                double ticksize;       // 最小变动价位
                double multiplier;     // 合约乘数
                double soft_alert;
                double hard_alert;     // 价格告警（单位:tick数）
                bool   max_min_ready;  // 是否有涨跌停值
            };

            struct bigsig_param_t
            {
                double pos_thr = NAN;
                double neg_thr = NAN;
                double pos_mult = NAN;
                double neg_mult = NAN;
                uint64_t valid_check = 0;
                bool is_fixed_thr = true;
                bool is_ready = false;
                uint64_t sample_size;
                bigsig_stat_t bigsig;
            };

            struct signal_param_t
            {
                signal_stat_t last_signal;
                signal_stat_t cmpl_signal;
                bool use_exch_time;
                bool is_delta_model;
            };

            struct bartop_param_t
            {
                uint64_t top_size;
                double take;
                double hl_ratio;
                double stop_loss;
                double take_profit;
                double prev_pos;
                double prev_neg;
            };

            struct take_param_t
            {
                double take;
                double low_take;
                uint64_t late_exec;
            };

            struct swing_param_t
            {
                double take;
                double stop_loss;
                double take_profit;
                double trailing_px;
            };

            struct bar_interval_param_t
            {
                double   take;
                bool     standardized;
                double   adjust[5];
                double   stop_loss;
                double   take_profit;
                uint64_t top_size;
                uint64_t checkpoints[10];
                uint64_t flat_time;
                double   pos_signal;
                double   neg_signal;
                double   pos_thresh;
                double   neg_thresh;
                int64_t  position;
                double   market_px;
            };

            struct volume_bar_param_t
            {
                enum trade_type
                {
                    None   = 0x0000,
                    Mean   = 0x0001,
                    Top    = 0x0002,
                    TopStd = 0x0004,
                    Px     = 0x0008
                };
                double   mean_take;
                double   top_take;
                double   topstd_take;
                double   px_take;
                uint64_t night_volume;
                uint64_t current_volume;
                double   volume_thresh;
                double   adjust[5];
                double   take_profit;
                double   stop_loss;
                int64_t  trade_logic;
                uint64_t max_trades;
                uint64_t flat_time;
                double   start_px;
                double   end_px;
                int64_t  position;
                bool     done;
                double   pos_signal;
                double   neg_signal;
            };

            struct volume_reverse_param_t
            {
                enum trade_type
                {
                    None = 0x0000,
                    Mean = 0x0001,
                    Std  = 0x0002,
                    Px   = 0x0004
                };
                double   mean_take;
                double   px_take;
                double   std_take;
                uint64_t base_volume_time;
                double   volume_thresh;
                double   adjust[5];
                double   take_profit;
                double   stop_loss;
                uint64_t checkpoints[10];
                int64_t  trade_logic;
                uint64_t flat_time;
                int64_t  start_volume;
                int64_t  end_volume;
                double   start_px;
                double   end_px;
                int64_t  base_volume;
                bool     start_checkpoint;
                int64_t  position;
                bool     one_reverse;
                bool     done;
                double   pos_signal;
                double   neg_signal;
            };

            struct top_param_t
            {
                enum trade_type
                {
                    None   = 0x0000,
                    Top    = 0x0001,
                    Std    = 0x0002,
                    StdSum = 0x0004
                };
                double   take;
                int64_t  trade_logic;
                bool     px_move;
                double   adjust[5];
                double   stop_loss;
                double   take_profit;
                uint64_t check_points_flatten[10];
                uint64_t top_size;
                uint64_t sample_stime;
                uint64_t sample_etime;
                uint64_t flat_time;
                bool     done;
                double   pos_signal;
                double   neg_signal;
                double   pos_thresh;
                double   neg_thresh;
                double   px_stime;
                int64_t  start_volume;
                int64_t  end_volume;
                int64_t  base_volume;
                bool     start_checkpoint;
                double   volume_reverse_ratio;
            };

            struct daily_param_t
            {
                double   ma5;
                double   mr_ratio;
                double   ma_ratio;
                uint64_t volume_prev1;
                uint64_t volume_prev2;
                double   volume_ratio;
                double   take;
                double   low_take;
                double   capital;
                double   stop_loss;
                double   px_enter;
                double   px_exit;
                double   score;
                int64_t  pos;
                int64_t  fund_bias;
                uint64_t exec_time;
                bool     done;
            };

            struct intraday_volume_param_t
            {
                uint64_t open_volume;
                uint64_t open_volume_time;
                uint64_t base_volume;
                uint64_t base_volume_time;
                bool     base_volume_done;
                uint64_t check_points[5];
                uint64_t flat_time;
                double   volume_thresh[5];
                uint64_t start_volume;
                uint64_t end_volume;
                double   px_open;
                double   px_close;
                int64_t  oi_open;
                int64_t  oi_close;
                int64_t  stage;
                double   take_profit[5];
                double   stop_loss[5];
                uint64_t size[5];
                uint64_t terminate;
                bool     done;
            };

            struct param_t
            {
                param_t() = default;
                enum
                {
                    TAKE,
                    SWING,
                    BAR_INTERVAL,
                    TOP,
                    VOLUME_REVERSE,
                    VOLUME_BAR,
                    DAILY,
                    BARTOP,
                    INTRADAY_VOLUME
                } type;

                union
                {
                    take_param_t take;
                    swing_param_t swing;
                    bar_interval_param_t bar_interval;
                    volume_bar_param_t volume_bar;
                    volume_reverse_param_t volume_reverse;
                    top_param_t top;
                    daily_param_t daily;
                    bartop_param_t bartop;
                    intraday_volume_param_t intraday_volume;
                } data;
                bigsig_param_t bigsig_param;
                signal_param_t signal_param;
                uint64_t bar_size;
            };

            struct risk_param_t
            {
                double max_loss;            // 已实现亏损上限（单位:tick数）
                double unrealized_max_loss; // 浮亏上限
            };

            struct regression_stat_t
            {
                std::string strategy_name;
                std::string tradingday;
                symbol_info_t trade_symbol;
                uint64_t size;
                enum
                {
                    SAME_TICK_PATS = 0,
                    SAME_TICK_TAKER = 1,
                    NEXT_TICK_MR = 2,
                    NEXT_TICK_MR_BIG_SIG = 3,
                    NEXT_TICK_SWING = 4,
                    EARLY_NEXT_TICK_MR = 5,
                    NEXT_TICK_TOP   = 6,
                    BAR_TOP         = 7,
                    DAILY_PLAIN     = 8,
                    BAR_INTERVAL    = 9,
                    VOLUME_REVERSE  = 10,
                    VOLUME_BAR      = 11,
                    INTRADAY_VOLUME = 12
                } pricer_type;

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
                    BEFORE_OPEN  = 0,
                    TRADING_HOUR = 1,
                    CLOSE_TIME   = 2,
                    AFTER_CLOSE  = 3
                } time_status;

                enum
                {
                    NORMAL     = 0,
                    SOFT_ALERT = 1,
                    HARD_ALERT = 2,
                    HIT_LIMIT  = 3,
                    NO_MAX_MIN = 4
                } mkt_status;

                enum
                {
                    LIMIT     = 0,
                    AG_LIMIT  = 1,
                    MARKET    = 2,
                    GFD_LIMIT = 3
                } exec_mode;

                uint64_t resume_time = 0L;     // 暂停后恢复交易的 exchange 时间（纳秒）
                uint64_t freeze_seconds;       // freeze() 持续秒数；0 表示未冻结
                uint64_t flat_seconds;         // stop 前平仓等待秒数
                bool use_signal = false;       // 是否订阅并消费 PUB_SIG
                bool use_bigsig = false;       // 是否启用 bigsig 阈值逻辑
                bool use_losswin = false;      // 是否插入 losswin_handler 责任链
                bool market_ready = false;     // 已收 ACK_MKT；可进入 *_md_logic
                uint64_t signal_ready;         // 已就绪因子位掩码；与 signals_ 下标对应
                bool is_start  = false;        // start() 后为 true；stop/kill 置 false
                uint64_t count = 0;            // 已处理 PUB_MKT tick 计数
            };
        }
    }
}

#endif
