/*
 * 2026 Hvate
 * All rights reserved.
 *
 * execution_report_t — FIX ExecutionReport（MsgType=8）的字段读写，pricer/broker_t 用它表示委托回报。
 */
#ifndef __PLOUTUS_FIX_SINGLE_GENERAL_ORDER_HANDLING_EXECUTION_REPORT_T__
#define __PLOUTUS_FIX_SINGLE_GENERAL_ORDER_HANDLING_EXECUTION_REPORT_T__

#include "fix/message_i.h"
#include "fix/types/fix_types.h"
#include "fix/types/optional_field_t.h"
#include "fix/types/utc_timestamp_t.h"

namespace ploutus
{
    namespace fix
    {
        namespace single_general_order_handling
        {
            class execution_report_t : public message_i
            {
                public:
                    types::msg_type_t msg_type() const override
                    {
                        return types::msg_type_t::EXECUTION_REPORT;
                    }

                    types::exec_type_t exec_type() const
                    {
                        return exec_type_;
                    }

                    void set_exec_type(types::exec_type_t value)
                    {
                        exec_type_ = value;
                    }

                    types::ord_status_t ord_status() const
                    {
                        return ord_status_;
                    }

                    void set_ord_status(types::ord_status_t value)
                    {
                        ord_status_ = value;
                    }

                    types::side_t side() const
                    {
                        return side_;
                    }

                    void set_side(types::side_t value)
                    {
                        side_ = value;
                    }

                    const types::optional_field_t<types::position_effect_t>& position_effect() const
                    {
                        return position_effect_;
                    }

                    types::optional_field_t<types::position_effect_t>& position_effect()
                    {
                        return position_effect_;
                    }

                    const types::optional_field_t<types::price_t>& last_px() const
                    {
                        return last_px_;
                    }

                    types::optional_field_t<types::price_t>& last_px()
                    {
                        return last_px_;
                    }

                    const types::optional_field_t<types::utc_timestamp_t>& transact_time() const
                    {
                        return transact_time_;
                    }

                    types::optional_field_t<types::utc_timestamp_t>& transact_time()
                    {
                        return transact_time_;
                    }

                private:
                    types::exec_type_t exec_type_ = types::exec_type_t::NEW;
                    types::ord_status_t ord_status_ = types::ord_status_t::NEW;
                    types::side_t side_ = types::side_t::BUY;
                    types::optional_field_t<types::position_effect_t> position_effect_;
                    types::optional_field_t<types::price_t> last_px_;
                    types::optional_field_t<types::utc_timestamp_t> transact_time_;
            };
        }
    }
}

#endif
