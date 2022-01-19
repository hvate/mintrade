/* 2016 Ping Xu
 * All rights reserved.
 */
#ifndef __PLOUTUS_SIGNAL_REL_T_
#define __PLOUTUS_SIGNAL_REL_T_

#include "algorithm_i.h"
#include "protobuf/market_data_t.pb.h"
#include <functional>
#include "datum_t.h"

namespace ploutus
{
    namespace signal
    {
        namespace algorithm
        {
            class rel_t final : public algorithm_i
            {
                public:
                    rel_t(
                            std::string src_contract,
                            double beta,
                            uint64_t seconds,
                            pwr_func_t pwr,
                            double src_ticksize,
                            double dep_ticksize);
                    virtual void process(const protobuf::market_data_t &md) override;
                    virtual bool is_ready() override
                    {
                        return src_datum_.is_ready() && dep_datum_.is_ready();
                    }
                    virtual double get_val() override;
                private:
                    std::string src_contract_;
                    double beta_;
                    datum_t<> src_datum_;
                    datum_t<> dep_datum_;
                    pwr_func_t pwr_;
                    double src_ticksize_;
                    double dep_ticksize_;
            };
        }
    }
}

#endif
