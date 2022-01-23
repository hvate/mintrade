/* 2014 Zhenyu Wu
 * All rights reserved.
 */
#ifndef __PLOUTUS_PROTOBUF_DB_T__
#define __PLOUTUS_PROTOBUF_DB_T__

#include "storage_t.h"
#include <boost/filesystem/path.hpp>
#include <map>
#include <mutex>
#include <memory>
#include <string>

namespace ploutus
{
    namespace protobuf
    {
        class db_t
        {
        public:
            db_t(const boost::filesystem::path & root);
            ~db_t() { }
            std::shared_ptr<storage_t> get_storage(const std::string & date);

        private:
            std::map<std::string, std::weak_ptr<storage_t>> stos_;
            std::mutex mutex_;
            boost::filesystem::path root_;
        };
    }
}

#endif
