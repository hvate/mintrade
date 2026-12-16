/*
 * 2026 Hvate
 * All rights reserved.
 *
 * instrument_t — FIX Instrument 组件，目前只有 Symbol（合约代码）。
 */
#ifndef __PLOUTUS_FIX_COMPONENT_INSTRUMENT_T__
#define __PLOUTUS_FIX_COMPONENT_INSTRUMENT_T__

#include "fix/types/fix_types.h"
#include "fix/types/optional_field_t.h"

namespace ploutus
{
    namespace fix
    {
        namespace component
        {
            class instrument_t
            {
                public:
                    types::optional_field_t<types::string_t>& symbol()
                    {
                        return symbol_;
                    }

                    const types::optional_field_t<types::string_t>& symbol() const
                    {
                        return symbol_;
                    }

                private:
                    types::optional_field_t<types::string_t> symbol_;
            };
        }
    }
}

#endif
