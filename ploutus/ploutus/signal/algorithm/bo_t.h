/* 2017 Ping Xu
 * All rights reserved.
 */
#ifndef __PLOUTUS_SIGNAL_BO_T__
#define __PLOUTUS_SIGNAL_BO_T__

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
            class bo_t final: public algorithm_i
            {
                public:
                    bo_t(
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
                    post_func_t post_;
                    datum_t<> datum_;
                    double ticksize_;
            };
        }
    }
}

#endif
