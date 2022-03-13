/* 2014 Zhenyu Wu
 * All rights reserved.
 */
#ifndef __PLOUTUS_DB_FILESYS_STORAGE_T__
#define __PLOUTUS_DB_FILESYS_STORAGE_T__

#include "../storage_i.h"
#include <string>
#include <memory>
#include <boost/filesystem/path.hpp>

namespace ploutus
{
    namespace db
    {
        namespace filesys
        {
            class storage_t : public storage_i
            {
            public:
                storage_t(const boost::filesystem::path & dir);

            private:
                virtual std::shared_ptr<journal_i> do_new_journal(const type_ptr_t & t) final;

            private:
                boost::filesystem::path dir_;
            };
        }
    }
}

#endif
