/* 2017 Ping Xu
 * All rights reserved.
 */
#ifndef __PLOUTUS_SIGNAL_TS_T__
#define __PLOUTUS_SIGNAL_TS_T__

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
            class ts_t final: public algorithm_i
            {
                public:
                    ts_t(
                        field_func_t field_func,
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
                    field_func_t field_func_;
                    pwr_func_t pwr_;
                    post_func_t post_;
                    datum_t<> datum_;
                    double ticksize_;
                    double skew_;
            };
        }
    }
}

#endif
