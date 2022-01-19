/* 2016 Ping Xu
 * All rights reserved.
 */
#ifndef __PLOUTUS_SIGNAL_VI_T__
#define __PLOUTUS_SIGNAL_VI_T__

#include "algorithm_i.h"
#include "datum_t.h"

namespace ploutus
{
    namespace signal
    {
        namespace algorithm
        {
            class vi_t : public algorithm_i
            {
                public:
                    vi_t(
                        field_func_t field_func,
                        post_func_t post,
                        size_t keep_extra,
                        uint64_t seconds,
                        uint64_t std_seconds);
                    virtual void process(const protobuf::market_data_t &md) override;
                    virtual bool is_ready() override
                    {
                        return raw_datum_.is_ready() && datum_.is_ready();
                    }
                    virtual double get_val() override;
                private:
                    struct data_t
                    {
                        uint64_t time;
                        double val;
                        double px;
                    };
                    field_func_t field_func_;
                    post_func_t post_;
                    datum_t<data_t> raw_datum_;
                    datum_t<> datum_;
            };
        }
    }
}

#endif
