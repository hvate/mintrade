/*
 * 2026 Hvate
 * All rights reserved.
 *
 * filesys::storage_t — 用文件系统实现的 storage_i：一个合约目录下按记录类型建 journal_t。
 */
#ifndef __PLOUTUS_DB_FILESYS_STORAGE_T__
#define __PLOUTUS_DB_FILESYS_STORAGE_T__

#include "db/storage_i.h"

#include <string>
#include <memory>
#include <boost/filesystem.hpp>

namespace ploutus
{
    namespace db
    {
        namespace filesys
        {
            class storage_t : public storage_i
            {
                public:
                    explicit storage_t(const boost::filesystem::path& dir);

                private:
                    virtual std::shared_ptr<journal_i> do_new_journal(const type_ptr_t& t) final;

                private:
                    boost::filesystem::path dir_;
            };
        }
    }
}

#endif
