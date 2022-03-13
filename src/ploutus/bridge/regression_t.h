/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 * @author Zhenyu Wu
 */
#ifndef __PLOUTUS_BRIDGE_REGRESSION_T__
#define __PLOUTUS_BRIDGE_REGRESSION_T__

#include "src/ploutus/pricer/strategy/regression_t.h"

#include <memory>
#include <string>

namespace ploutus
{
    namespace bridge
    {
        class regression_t
        {
            public:
                regression_t(const std::string& input_param);
                regression_t(const regression_t&) = delete;
                regression_t& operator = (const regression_t&) = delete;
                ~regression_t() = default;

            public:
                bool is_stop();
                double get_pnl();
                std::string spit();
                void feed(int type, const std::string& buffer);

            private:
                template <typename P>
                void core_feed(int type, const std::string& buffer)
                {
                    P p;
                    p.ParseFromString(buffer);
                    protobuf::msg_t pub = {decltype(protobuf::msg_t::type)(type), &p};
                    core_->recv(pub);
                }

            private:
                class td_t;
                class ss_t;
                using core_t = pricer::strategy::regression_t;

            private:
                std::shared_ptr<td_t> td_;
                std::shared_ptr<ss_t> ss_;
                std::shared_ptr<core_t> core_;
        };
    }
}

#endif
