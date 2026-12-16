/*
 * 2026 Hvate
 * All rights reserved.
 *
 * filesys::journal_t — 用文件系统实现的流水：一个日期一个文本文件（YYYYMMDD[.tag].txt），追加写入，tail 从最新的日期往前读。
 */
#ifndef __PLOUTUS_DB_FILE_SYS_JOURNAL_I__
#define __PLOUTUS_DB_FILE_SYS_JOURNAL_I__

#include "db/journal_i.h"
#include "ploutus/utils/date_serializer_t.h"

#include <mutex>
#include <boost/filesystem.hpp>

namespace ploutus
{
    namespace db
    {
        namespace filesys
        {
            class journal_t : public journal_i
            {
                public:
                    journal_t(journal_i::type_ptr_t type, const boost::filesystem::path dir);
                    virtual bool append(entry_ptr_t) final;
                    virtual std::vector<entry_ptr_t> tail(size_t n) const final;
                    using journal_i::tail;

                private:
                    std::mutex mutex_;
                    boost::filesystem::path dir_;
                    utils::date_serializer_t writer_;
                    ploutus::time::calendar_time_t latest_;
            };
        }
    }
}

#endif
