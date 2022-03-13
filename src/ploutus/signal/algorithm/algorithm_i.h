/* 2016 Zhenyu Wu, Ping Xu
 * All rights reserved.
 */
#ifndef __PLOUTUS_SIGNAL_ALGORITHM_ALGORITHM_I__
#define __PLOUTUS_SIGNAL_ALGORITHM_ALGORITHM_I__

#include "src/ploutus/protobuf/market_data_t.pb.h"
#include <utility>
#include <functional>

namespace ploutus
{
    namespace signal
    {
        namespace algorithm
        {
            typedef std::function<double(double)> pwr_func_t;
            typedef std::function<double(double, double, double)> calc_func_t;
            typedef std::function<double(double, double, double)> tv_pwr_func_t;
            typedef std::function<double(double, double, double, size_t)> post_func_t;
            typedef std::function<double(const protobuf::market_data_t&)> field_func_t;
            typedef std::function<std::pair<double, double>(double, double, double, double)> weight_func_t;

            class algorithm_i
            {
                public:
                    algorithm_i();
                    virtual ~algorithm_i();

                public:
                    virtual bool is_ready() = 0;
                    virtual double get_val() = 0;
                    virtual void process(const protobuf::market_data_t &md) = 0;
            };
        }
    }
}


#endif
