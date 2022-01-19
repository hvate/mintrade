/* 2016 Ping Xu
 * All rights reserved.
 */
#ifndef __PLOUTUS_SIGNAL_RET_T__
#define __PLOUTUS_SIGNAL_RET_T__

#include "algorithm_i.h"
#include "datum_t.h"

namespace ploutus
{
    namespace signal
    {
        namespace algorithm
        {
            class ret_t final: public algorithm_i
            {
                public:
                    ret_t(
                            field_func_t field_func,
                            int64_t seconds);
                    virtual void process(const protobuf::market_data_t &md) override;
                    virtual bool is_ready() override
                    {
                        return datum_.is_ready();
                    }
                    virtual double get_val() override;
                private:
                    field_func_t field_func_;
                    datum_t<> datum_;
            };
        }
    }
}

#endif
