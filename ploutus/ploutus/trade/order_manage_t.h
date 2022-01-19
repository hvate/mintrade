/* 2016 Ping Xu
 * All rights reserved.
 */
#ifndef __PLOUTUS_OMS_ORDER_MANAGE_T__
#define __PLOUTUS_OMS_ORDER_MANAGE_T__

#include "order_handler_i.h"

#include <memory>
#include <map>
#include <list>
#include <mutex>

namespace ploutus
{
    namespace trade
    {
        class order_manage_t final: public order_handler_i
        {
            private:
                order_manage_t(
                        const std::shared_ptr<order_handler_i> & decoratee);
            public:
                static std::shared_ptr<order_manage_t> new_order_manager(
                        const std::shared_ptr<order_handler_i> & decoratee);
                ~order_manage_t(void);
                order_manage_t(const order_manage_t &) = delete;
                order_manage_t & operator = (const order_manage_t &) = delete;
            private:
                virtual bool pre_place_order(
                        protobuf::place_order_t & order,
                        protobuf::order_result_t & result) override;
                virtual bool post_place_order(
                        protobuf::place_order_t & order,
                        protobuf::order_result_t & result,
                        const bool sucess) override;
                virtual void pre_on_result(
                        protobuf::order_result_t & result) override;
                virtual void post_on_result(
                        protobuf::order_result_t & result) override;

            private:
                struct state_t
                {
                    int64_t filled_volume;
                    int64_t remain_volume;
                    int64_t cancel_volume;
                    double avg_filled_price;
                    bool done;
                    protobuf::place_order_t place_order;
                    std::list<protobuf::order_result_t> order_results;
                    std::shared_ptr<protobuf::cancel_order_t> cancel_order;
                };
            private:
                std::map<uint64_t, state_t> id2state_;
                std::mutex mutex_;

        };
    }
}

#endif

