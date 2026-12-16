/*
 * 2026 Hvate
 * All rights reserved.
 *
 * journal_i — 一个合约下一种记录的流水：追加、取最近 n 条、判断时间是否回退。
 */
#ifndef __PLOUTUS_DB_JOURNAL_I__
#define __PLOUTUS_DB_JOURNAL_I__

#include "etype_i.h"
#include "entry_i.h"

#include <memory>
#include <vector>
#include <type_traits>

namespace ploutus
{
    namespace db
    {
        class journal_i
        {
            public:
                typedef std::shared_ptr<entry_i> entry_ptr_t;
                typedef std::shared_ptr<const etype_i> type_ptr_t;

            public:
                journal_i(type_ptr_t type);
                virtual ~journal_i() { }
                virtual bool append(entry_ptr_t) = 0;
                virtual std::vector<entry_ptr_t> tail(size_t n) const = 0;
                type_ptr_t type() const;

                template <typename E>
                std::vector<std::shared_ptr<E>> tail(size_t n) const
                {
                    static_assert(std::is_base_of<entry_i, E>::value, "E must be inherited from entry_i");
                    std::vector<std::shared_ptr<E>> entries;
                    auto bases = tail(n);

                    for (auto base : bases)
                    {
                        entries.push_back(std::dynamic_pointer_cast<E, entry_i>(base));
                    }
                    
                    return entries;
                }

                bool is_time_stale(const time::calendar_time_t& now, const time::calendar_time_t& latest);

            private:
                type_ptr_t type_;
        };
    }
}

#endif
