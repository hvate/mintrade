/*
 * 2026 Hvate
 * All rights reserved.
 *
 * db_i — 按合约分开存放的记录库接口：按合约取（第一次时新建）storage_i，具体怎么存由派生类决定。
 */
#ifndef __PLOUTUS_DB_DB_I__
#define __PLOUTUS_DB_DB_I__

#include "storage_i.h"

#include <map>
#include <mutex>
#include <memory>
#include <string>

namespace ploutus
{
    namespace db
    {
        class db_i
        {
            public:
                using instr_t = std::string;
                using storage_ptr_t = std::shared_ptr<storage_i>;

            public:
                storage_ptr_t get_storage(const instr_t& instr);
                virtual ~db_i() { }

            public:
                virtual storage_ptr_t do_new_storage(const instr_t& instr) = 0;

            private:
                std::mutex mutex_;
                std::map<std::string, storage_ptr_t> storages_;
        };

        template <typename ET>
        struct journal_getter
        {
            template <typename ...ARGS>
            std::shared_ptr<journal_i> operator () (std::shared_ptr<db_i> db, const std::string& instr, ARGS... args)
            {
                return db->get_storage(instr)->get_journal(journal_i::type_ptr_t(new ET(args...)));
            }
        };
    }
}

#endif
