/*
 * 2026 Hvate
 * All rights reserved.
 */

#ifndef __PLOUTUS_FIX_MESSAGE_I__
#define __PLOUTUS_FIX_MESSAGE_I__

#include "fix/types/fix_types.h"

namespace ploutus
{
    namespace fix
    {
        class message_i
        {
            public:
                virtual ~message_i() = default;
                virtual types::msg_type_t msg_type() const = 0;
        };
    }
}

#endif
