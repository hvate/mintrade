/*
* Copyrights (c) 2014 Zhenyu Wu
* All rights reserved.
*/
#include "line_serializer_t.h"
#include <boost/filesystem.hpp>
#include <cassert>
#include <cstring>
#include <cerrno>
#include <iostream>

using namespace ploutus::utils;
using boost::filesystem::path;
using ploutus::os::ofstream;
using ploutus::os::ifstream;

line_serializer_t::line_serializer_t(const path & f)
    : stream_serializer_t<ofstream>(ofs_), file_(f)
{
}

line_serializer_t::~line_serializer_t()
{
    if (ofs_.is_open())
    {
        auto size = ofs_.tellp();
        ofs_.close();
        if (size == ofstream::streamoff(0))
        {
            boost::filesystem::remove(file_);
        }
    }
}

void line_serializer_t::lazy_open()
{
    if (!ofs_.is_open())
    {
        using boost::filesystem::create_directories;
        create_directories(file_.parent_path());
#ifdef __GNUC__
        ofs_.open(file_.string(), ofstream::app);
#else
        ofs_.open(file_.wstring(), ofstream::app);
#endif
    }
}

line_deserializer_t::line_deserializer_t(const path & f)
    : stream_deserializer_t<ifstream>(ifs_)
{
#ifdef __GNUC__
    ifs_.open(f.string());
#else
    ifs_.open(f.wstring());
#endif
    if (!ifs_)
    {
#ifndef __GNUC__
#pragma warning(push)
#pragma warning(disable: 4996)
#endif
        std::cout << "error is " << std::strerror(errno) << ": " << errno << std::endl;
#ifndef __GNUC__
#pragma warning(pop)
#endif
    }
    assert(ifs_);
    finish();
}
