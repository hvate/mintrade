/* 2017 Ping Xu
 * All rights reserved.
 */
#ifndef __PLOUTUS_SIGNAL_BD_T__
#define __PLOUTUS_SIGNAL_BD_T__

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
            class bd_t final: public algorithm_i
            {
                public:
                    bd_t(
                        pwr_func_t pwr,
                        post_func_t post,
                        int64_t seconds);
                    virtual void process(const protobuf::market_data_t &md) override;
                    virtual bool is_ready() override
                    {
                        return datum_.is_ready();
                    }
                    virtual double get_val() override;
                private:
                    pwr_func_t pwr_;
                    post_func_t post_;
                    datum_t<> datum_;
            };
        }
    }
}

#endif
