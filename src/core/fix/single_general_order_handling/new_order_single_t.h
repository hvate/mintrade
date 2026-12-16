/*
 * 2026 Hvate
 * All rights reserved.
 *
 * new_order_single_t — FIX NewOrderSingle（MsgType=D）的字段读写，pricer/broker_t 用它表示下单请求。
 */
#ifndef __PLOUTUS_FIX_SINGLE_GENERAL_ORDER_HANDLING_NEW_ORDER_SINGLE_T__
#define __PLOUTUS_FIX_SINGLE_GENERAL_ORDER_HANDLING_NEW_ORDER_SINGLE_T__

#include "fix/message_i.h"
#include "fix/component/instrument_t.h"
#include "fix/component/order_qty_data_t.h"
#include "fix/types/fix_types.h"
#include "fix/types/optional_field_t.h"
#include "fix/types/utc_timestamp_t.h"

#include <string>

namespace ploutus
{
    namespace fix
    {
        namespace single_general_order_handling
        {
            class new_order_single_t : public message_i
            {
                public:
                    types::msg_type_t msg_type() const override
                    {
                        return types::msg_type_t::NEW_ORDER_SINGLE;
                    }

                    std::string& cl_ord_id()
                    {
                        return cl_ord_id_;
                    }

                    const std::string& cl_ord_id() const
                    {
                        return cl_ord_id_;
                    }

                    component::instrument_t& instrument()
                    {
                        return instrument_;
                    }

                    const component::instrument_t& instrument() const
                    {
                        return instrument_;
                    }

                    types::side_t& side()
                    {
                        return side_;
                    }

                    const types::side_t& side() const
                    {
                        return side_;
                    }

                    types::ord_type_t& ord_type()
                    {
                        return ord_type_;
                    }

                    const types::ord_type_t& ord_type() const
                    {
                        return ord_type_;
                    }

                    types::optional_field_t<types::price_t>& price()
                    {
                        return price_;
                    }

                    const types::optional_field_t<types::price_t>& price() const
                    {
                        return price_;
                    }

                    component::order_qty_data_t& order_qty_data()
                    {
                        return order_qty_data_;
                    }

                    const component::order_qty_data_t& order_qty_data() const
                    {
                        return order_qty_data_;
                    }

                    types::utc_timestamp_t& transact_time()
                    {
                        return transact_time_;
                    }

                    const types::utc_timestamp_t& transact_time() const
                    {
                        return transact_time_;
                    }

                    types::optional_field_t<types::position_effect_t>& position_effect()
                    {
                        return position_effect_;
                    }

                    const types::optional_field_t<types::position_effect_t>& position_effect() const
                    {
                        return position_effect_;
                    }

                private:
                    std::string cl_ord_id_;
                    component::instrument_t instrument_;
                    types::side_t side_ = types::side_t::BUY;
                    types::ord_type_t ord_type_ = types::ord_type_t::LIMIT;
                    types::optional_field_t<types::price_t> price_;
                    component::order_qty_data_t order_qty_data_;
                    types::utc_timestamp_t transact_time_;
                    types::optional_field_t<types::position_effect_t> position_effect_;
            };
        }
    }
}

#endif
