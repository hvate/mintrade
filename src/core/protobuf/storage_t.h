/*
 * 2026 Hvate
 * All rights reserved.
 *
 * protobuf::storage_t — 只追加的 protobuf 消息文件：每条先写 4 字节小端长度，再写序列化内容，写完立即 flush。
 */
#ifndef __PLOUTUS_PROTOBUF_STORAGE_T__
#define __PLOUTUS_PROTOBUF_STORAGE_T__

#include "storage_t.h"
#include "os/fstream.h"
#include "protobuf/query_t.pb.h"
#include "protobuf/signal_t.pb.h"
#include "ploutus/log/logger_t.h"
#include "ploutus/utils/endian_t.h"
#include "protobuf/market_data_t.pb.h"
#include "protobuf/market_update_t.pb.h"
#include "protobuf/signal_update_t.pb.h"

#include <mutex>
#include <boost/filesystem.hpp>

namespace ploutus
{
    namespace protobuf
    {
        class storage_t
        {
            public:
                explicit storage_t(const boost::filesystem::path& path)
                  : ofs_(path.string(), os::ofstream::app | os::ofstream::binary)
                {
                }

                ~storage_t() { }

                template<typename T>
                void append(const T& update)
                {
                    std::string data;
                    update.SerializeToString(&data);
                    uint32_t size = data.size();
                    ploutus::endian::native_to_little_inplace(size);
                    std::lock_guard<std::mutex> lock(mutex_);
                    ofs_.write((char*)&size, sizeof(size));
                    ofs_.write(data.c_str(), data.size());
                    ofs_.flush();
                }

            private:
                os::ofstream ofs_;
                std::mutex mutex_;
        };
    }
}

#endif
