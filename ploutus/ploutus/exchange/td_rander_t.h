/*
 * Copyrights (c) 2014 Zhenyu Wu
 * All rights reserved.
 */
#ifndef __PLOUTUS_EXCHANGE_TD_RANDER_T__
#define __PLOUTUS_EXCHANGE_TD_RANDER_T__

#include "../../i/sender_i.h"
#include "../../protobuf/msg_t.h"

#include <memory>
#include <random>

namespace ploutus
{
    namespace exchange
    {

        class td_rander_t : public i::sender_i
        {
            public:
                td_rander_t(
                        unsigned int seed = 0,
                        double pass = 1);

                ~td_rander_t();

                virtual void send(
                        protobuf::msg_t & req,
                        std::shared_ptr<i::receptor_i> receptor) override final;
            private:
                std::default_random_engine engine_;
                std::uniform_real_distribution<> dist_;
                double pass_;
        };
    }
}
#endif
