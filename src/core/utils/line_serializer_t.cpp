/*
 * 2026 Hvate
 * All rights reserved.
 *
 * line_serializer_t 实现 — 延迟以追加方式打开、关闭时删掉空文件、读的文件打不开时记错误日志。
 */

#include "line_serializer_t.h"
#include "ploutus/log/logger_t.h"

using namespace ploutus::utils;
using ploutus::os::ofstream;
using ploutus::os::ifstream;

using boost::filesystem::path;
using boost::filesystem::remove;
using boost::filesystem::create_directories;

line_serializer_t::line_serializer_t(const path& f)
  : stream_serializer_t<ofstream>(ofs_), file_(f)
{
}

line_serializer_t::~line_serializer_t()
{
    if (ofs_.is_open())
    {
        auto size = ofs_.tellp();
        ofs_.close();
        if (size == std::streamoff(0)) remove(file_);
    }
}

void line_serializer_t::lazy_open()
{
    if (!ofs_.is_open())
    {
        create_directories(file_.parent_path());
        ofs_.open(file_.string(), ofstream::app);
    }
}

line_deserializer_t::line_deserializer_t(const path& f)
  : stream_deserializer_t<ifstream>(ifs_)
{
    ifs_.open(f.string());
    if (!ifs_)
    {
        PLOUTUS_LOGE("[line_serializer][line_deserializer] failed to open {}: {} ({})", f.string(), std::strerror(errno), errno);
    }

    assert(ifs_);
    finish();
}
