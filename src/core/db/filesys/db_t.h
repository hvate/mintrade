/*
 * 2026 Hvate
 * All rights reserved.
 *
 * filesys::db_t — 用文件系统实现的 db_i：根目录下每个合约一个子目录。
 */
#ifndef __PLOUTUS_DB_FILESYS_DB_T__
#define __PLOUTUS_DB_FILESYS_DB_T__

#include "db/db_i.h"
#include "storage_t.h"

#include <string>
#include <memory>
#include <boost/filesystem.hpp>

namespace ploutus
{
    namespace db
    {
        namespace filesys
        {
            class db_t : public db_i
            {
                public:
                    explicit db_t(const boost::filesystem::path& dir);

                private:
                    virtual std::shared_ptr<storage_i> do_new_storage(const std::string& instr) final;

                private:
                    boost::filesystem::path dir_;
            };
        }
    }
}

#endif
