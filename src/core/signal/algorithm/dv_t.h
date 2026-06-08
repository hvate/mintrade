/*
 * 2026 Hvate
 * All rights reserved.
 */
#ifndef __PLOUTUS_SIGNAL_DV_T__
#define __PLOUTUS_SIGNAL_DV_T__

#include "algorithm_i.h"
#include "datum_t.h"


namespace ploutus
{
    namespace signal
    {
        namespace algorithm
        {
            class dv_t final : public algorithm_i
            {
                public:
                    dv_t(int64_t seconds);
                    virtual void process(const protobuf::market_data_t &md) override;
                    virtual bool is_ready() override
                    {
                        return datum2_.is_ready();
                    }
                    virtual double get_val() override;

                private:
                    datum_t<> datum1_;
                    datum_t<> datum2_;
            };
        }
    }
}

#endif
