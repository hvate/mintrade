/* 2016 Zhenyu Wu, Ping Xu
 * All rights reserved.
 */
#ifndef __PLOUTUS_SIGNAL_BV_T__
#define __PLOUTUS_SIGNAL_BV_T__

#include "algorithm_i.h"

#include "datum_t.h"
#include <functional>
#include <deque>

namespace ploutus
{
    namespace signal
    {
        namespace algorithm
        {
            class bv_t final: public algorithm_i
            {
                public:
                    bv_t(
                            calc_func_t calc,
                            pwr_func_t pwr,
                            post_func_t post,
                            size_t keep_extra,
                            int64_t seconds,
                            double ticksize);
                    virtual void process(const protobuf::market_data_t &md) override;
                    virtual bool is_ready() override
                    {
                        return datum_.is_ready();
                    }
                    virtual double get_val() override;
                private:
                    calc_func_t calc_;
                    pwr_func_t pwr_;
                    post_func_t post_;
                    double ticksize_;
                    datum_t<> datum_;
            };
        }
    }
}

#endif
