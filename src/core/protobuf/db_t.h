/*
 * 2026 Hvate
 * All rights reserved.
 *
 * protobuf::db_t — protobuf 消息落盘库：根目录下一个日期一个文件，同一日期共用一个 storage_t（弱引用缓存，没人用时关闭文件）。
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
