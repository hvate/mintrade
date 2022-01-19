/* 2017 Ping Xu
 * All rights reserved.
 */
#ifndef __PLOUTUS_SIGNAL_DO_T__
#define __PLOUTUS_SIGNAL_DO_T__

#include "algorithm_i.h"
#include "datum_t.h"
#include <functional>

namespace ploutus
{
    namespace signal
    {
        namespace algorithm
        {
            class do_t final: public algorithm_i
            {
                public:
                    do_t(
                        pwr_func_t pwr,
                        int64_t seconds);
                    virtual void process(const protobuf::market_data_t &md) override;
                    virtual bool is_ready() override
                    {
                        return datum2_.is_ready();
                    }
                    virtual double get_val() override;
                private:
                    pwr_func_t pwr_;
                    datum_t<> datum1_;
                    datum_t<> datum2_;
            };
        }
    }
}

#endif
