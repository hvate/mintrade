/*
 * 2026 Hvate
 * All rights reserved.
 *
 * db_t — 本模块核心类型声明。
 */
#ifndef __PLOUTUS_PROTOBUF_DB_T__
#define __PLOUTUS_PROTOBUF_DB_T__

#include "storage_t.h"
#include <map>
#include <mutex>
#include <memory>
#include <string>
#include <boost/filesystem.hpp>

namespace ploutus
{
    namespace protobuf
    {
        class db_t
        {
            public:
                explicit db_t(const boost::filesystem::path& root);
                ~db_t() { }
                std::shared_ptr<storage_t> get_storage(const std::string& date);

            private:
                std::mutex mutex_;
                boost::filesystem::path root_;
                std::map<std::string,std::weak_ptr<storage_t>> stos_;
        };
    }
}

#endif
