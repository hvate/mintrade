/*
 * 2026 Hvate
 * All rights reserved.
 *
 * etype_i — 抽象接口定义。
 */
#ifndef __PLOUTUS_DB_ETYPE_I__
#define __PLOUTUS_DB_ETYPE_I__

#include "entry_i.h"
#include <string>

namespace ploutus
{
    namespace db
    {
        class etype_i
        {
            public:
                typedef std::shared_ptr<entry_i> entry_ptr_t;

            public:
                virtual ~etype_i() { }
                virtual std::string tag() const = 0;
                virtual std::shared_ptr<entry_i> new_entry() const = 0;
                virtual bool is_multiple_entries_sametime() const
                {
                    return false;
                }
        };
    }
}

#endif
