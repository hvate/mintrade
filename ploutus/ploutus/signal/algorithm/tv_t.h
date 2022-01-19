/* 2016 Ping Xu
 * All rights reserved.
 */
#ifndef __PLOUTUS_SIGNAL_TV_T__
#define __PLOUTUS_SIGNAL_TV_T__

#include "algorithm_i.h"
#include "datum_t.h"

namespace ploutus
{
    namespace signal
    {
        namespace algorithm
        {
            class tv_t final: public algorithm_i
            {
                public:
                    tv_t(
                            weight_func_t weight_func,
                            tv_pwr_func_t tv_pwr,
                            uint64_t seconds,
                            double multiplier,
			                double ticksize);
                    virtual void process(const protobuf::market_data_t &md) override;
                    virtual bool is_ready() override
                    {
                        return datum_.is_ready();
                    }
                    virtual double get_val() override;
                private:
                    struct data_t
                    {
                        uint64_t time;
                        double val1;
                        double val2;
                        double mid_px;
                        double cum_val1;
                        double cum_val2;
                        double turnover;
                        double volume;
                    };
                    weight_func_t weight_func_;
                    tv_pwr_func_t tv_pwr_;
                    double multiplier_;
		            double ticksize_;
                    datum_t<data_t> datum_;
            };
        }
    }
}

#endif
