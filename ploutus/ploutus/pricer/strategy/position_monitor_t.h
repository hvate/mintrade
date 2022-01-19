/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 * @author, Ping Xu
 */
#ifndef __PLOUTUS_PRICER_STRATEGY_POSITION_MONITOR_T__
#define __PLOUTUS_PRICER_STRATEGY_POSITION_MONITOR_T__

#include <mutex>
#include <cmath>

namespace ploutus
{
    namespace pricer
    {
        namespace strategy
        {
            class position_monitor_t
            {
                public:
                    struct position_t
                    {
                        double realized_pnl = 0.0;
                        double unrealized_pnl = 0.0;
                        double theo_r_pnl = 0.0;
                        double theo_u_pnl = 0.0;
                        int64_t current_position = 0;
                        int64_t theo_position = 0;
                        double theo_price = NAN;
                        double avg_filled_price = NAN;
                        double avg_target_price = NAN;
                        uint64_t total_volume = 0L;
                        double total_commission = 0.0;
                        double total_theo_commission =0.0;
                        double avg_slippage = 0.0;

                        double get_total_pnl() const
                        {
                            return realized_pnl + unrealized_pnl -total_commission;
                        }
                        double get_total_theo_pnl() const
                        {
                            return theo_r_pnl + theo_u_pnl - total_theo_commission;
                        }
                    };
                public:
                    position_monitor_t(
                            const std::string & contract,
                            const std::string & commission_mode,
                            double commission_rate,
                            double ticksize,
                            double multiplier);

                    position_monitor_t(const std::string & contract);

                    void on_order_placed(
                            int64_t volume,
                            double price);
                    void on_order_rejected(int64_t volume);
                    void on_trade_done(
                            int64_t filled_volume,
                            int64_t cancel_volume,
                            double filled_price);
                    void on_price_updated(
                            double mid_px);

                    position_t get_position() const;

                    void log(const std::string & prefix);
                private:
                    position_monitor_t(
                            const std::string & contract,
                            const std::string & symbol);
                    double calc_commission(int64_t volume, double price);
                    void update_avg_slippage();
                private:
                    mutable std::mutex mutex_;
                    position_t position_;

                    const std::string contract_;
                    const bool commission_mode_fixed_;
                    const double commission_rate_;
                    const double ticksize_;
                    const double multiplier_;
            };
        }
    }
}

#endif
