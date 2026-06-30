/*
 * 2026 Hvate
 * All rights reserved.
 *
 * order_qty_data_t — 本模块核心类型声明。
 */
#ifndef __PLOUTUS_FIX_COMPONENT_ORDER_QTY_DATA_T__
#define __PLOUTUS_FIX_COMPONENT_ORDER_QTY_DATA_T__

#include "fix/types/fix_types.h"
#include "fix/types/optional_field_t.h"

namespace ploutus
{
    namespace fix
    {
        namespace component
        {
            class order_qty_data_t
            {
                public:
                    types::optional_field_t<types::qty_t>& order_qty()
                    {
                        return order_qty_;
                    }

                    const types::optional_field_t<types::qty_t>& order_qty() const
                    {
                        return order_qty_;
                    }

                private:
                    types::optional_field_t<types::qty_t> order_qty_;
            };
        }
    }
}

#endif
