/* 2014 Zhenyu Wu
 * All rights reserved.
 */
#ifndef __PLOUTUS_PROTOBUF_STORAGE_T__
#define __PLOUTUS_PROTOBUF_STORAGE_T__

#include "protobuf/query_t.pb.h"
#include "protobuf/signal_t.pb.h"
#include "protobuf/market_data_t.pb.h"
#include "protobuf/market_update_t.pb.h"
#include "protobuf/signal_update_t.pb.h"

#include "../os/fstream.h"
#include "../log/logger_t.h"
#include <boost/filesystem/path.hpp>
#include <boost/endian/conversion.hpp>

#include <mutex>

#include "storage_t.h"


namespace ploutus
{
    namespace protobuf
    {
        class storage_t
        {
        public:
            storage_t(const boost::filesystem::path & path)
                : ofs_(path.string(), os::ofstream::app | os::ofstream::binary)
            {
            }

            ~storage_t() { }
            template<typename T>
            void append(const T &update)
            {
                std::string data;
                update.SerializeToString(&data);
                uint32_t size = data.size();
                boost::endian::native_to_little_inplace(size);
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
