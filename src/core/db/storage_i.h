/*
 * 2026 Hvate
 * All rights reserved.
 *
 * storage_i — 一个合约的存储：按记录类型取（第一次时新建）journal_i。
 */
#ifndef __PLOUTUS_DB_STORAGE_I__
#define __PLOUTUS_DB_STORAGE_I__

#include "etype_i.h"
#include "journal_i.h"

#include <map>
#include <mutex>
#include <memory>
#include <functional>

namespace ploutus
{
    namespace db
    {
        class storage_i
        {
            public:
                typedef std::shared_ptr<journal_i> journal_ptr_t;
                typedef std::shared_ptr<const etype_i> type_ptr_t;

            public:
                journal_ptr_t get_journal(const type_ptr_t& type);
                virtual ~storage_i() { }

            private:
                virtual journal_ptr_t do_new_journal(const type_ptr_t& t) = 0;
                struct type_comp_t
                {
                    bool operator () (const type_ptr_t& t1, const type_ptr_t& t2) const
                    {
                        return t1->tag() < t2->tag();
                    }
                };

            private:
                std::mutex mutex_;
                std::map<type_ptr_t, journal_ptr_t, type_comp_t> journals_;
        };
    }
}

#endif
