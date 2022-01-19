/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 * @author, Ping Xu
 */
#ifndef __PLOUTUS_OMS_SELF_TRADE_CHECKER_T__
#define __PLOUTUS_OMS_SELF_TRADE_CHECKER_T__

#include "order_handler_i.h"

#include <memory>
#include <mutex>
#include <map>

namespace ploutus
{
    namespace trade
    {
        class self_trade_checker_t final: public order_handler_i
        {
            private:
                self_trade_checker_t(
                    const std::shared_ptr<order_handler_i> & handler);
                virtual bool pre_place_order(
                        protobuf::place_order_t & order,
                        protobuf::order_result_t & result) override;
                virtual bool post_place_order(
                        protobuf::place_order_t & order,
                        protobuf::order_result_t & result,
                        const bool success) override;
                virtual void pre_on_result(
                        protobuf::order_result_t & result) override;
                virtual void post_on_result(
                        protobuf::order_result_t & result) override;
            public:
                static std::shared_ptr<self_trade_checker_t> new_self_trade_checker(
                    const std::shared_ptr<order_handler_i> & handler = std::shared_ptr<order_handler_i>());
                ~self_trade_checker_t(void);
                self_trade_checker_t(const self_trade_checker_t &) = delete;
                self_trade_checker_t & operator = (const self_trade_checker_t &) = delete;
            private:
                class impl_t;
                std::unique_ptr<impl_t> m_impl;
        };
    }
}

#endif
