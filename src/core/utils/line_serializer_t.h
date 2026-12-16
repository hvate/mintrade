/*
 * 2026 Hvate
 * All rights reserved.
 *
 * line_serializer_t / line_deserializer_t — 一个文本文件的记录读写：一条记录一行、字段以空格分隔；写的文件第一次写入时才创建，关闭时为空就删掉。
 */
#ifndef __PLOUTUS_UTILS_LINE_SERIALIZER_T__
#define __PLOUTUS_UTILS_LINE_SERIALIZER_T__

#include "os/fstream.h"
#include "stream_serializer_t.h"
#include <boost/filesystem.hpp>

namespace ploutus
{
    namespace utils
    {
        class line_serializer_t : public stream_serializer_t<os::ofstream>
        {
            public:
                explicit line_serializer_t(const boost::filesystem::path& f);
                virtual ~line_serializer_t();
                virtual void lazy_open() override;

            private:
                os::ofstream ofs_;
                const boost::filesystem::path file_;
        };

        class line_deserializer_t : public stream_deserializer_t<os::ifstream>
        {
            public:
                explicit line_deserializer_t(const boost::filesystem::path& f);

            private:
                os::ifstream ifs_;
        };
    }
}

#endif
