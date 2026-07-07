/*
 * 2026 Hvate
 * All rights reserved.
 *
 * line_serializer_t — 本模块核心类型声明。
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
