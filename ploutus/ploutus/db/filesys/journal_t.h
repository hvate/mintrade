/* 2014 Zhenyu Wu
 * All rights reserved.
 */
#ifndef __PLOUTUS_DB_FILE_SYS_JOURNAL_I__
#define __PLOUTUS_DB_FILE_SYS_JOURNAL_I__

#include "../journal_i.h"
#include "../../utils/date_serializer_t.h"
#include <boost/filesystem/path.hpp>
#include <set>
#include <mutex>

namespace ploutus
{
    namespace db
    {
        namespace filesys
        {
            class journal_t: public journal_i
            {
            public:
                journal_t(
                    journal_i::type_ptr_t type,
                    const boost::filesystem::path dir);
                virtual bool append(entry_ptr_t) final;
                virtual std::vector<entry_ptr_t> tail(size_t n) const final;
                using journal_i::tail;
            private:
                boost::filesystem::path dir_;
                utils::date_serializer_t writer_;
                ploutus::time::calendar_time_t latest_;
                std::mutex mutex_;
            };
        }
    }
}

#endif