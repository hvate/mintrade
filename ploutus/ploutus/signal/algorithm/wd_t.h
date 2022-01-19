/* 2017 Ping Xu
 * All rights reserved.
 */
#ifndef __PLOUTUS_SIGNAL_WD_T__
#define __PLOUTUS_SIGNAL_WD_T__

#include "algorithm_i.h"
#include "datum_t.h"

namespace ploutus
{
    namespace signal
    {
        namespace algorithm
        {
            class wd_t : public algorithm_i
            {
                public:
                    wd_t(
                            field_func_t field_func,
                            post_func_t post,
                            size_t keep_extra,
                            uint64_t seconds);
                    virtual void process(const protobuf::market_data_t &md) override;
                    virtual bool is_ready() override
                    {
                        return datum_.is_ready();
                    }
                    virtual double get_val() override;
                private:
                    field_func_t field_func_;
                    post_func_t post_;
                    datum_t<> datum_;
            };
	}
    }
}

#endif
