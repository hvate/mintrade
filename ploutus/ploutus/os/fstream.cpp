/*
 * Copyrights (c) 2014 Zhenyu Wu
 * All rights reserved.
 */
#include "fstream.h"
#include <cstdio>
#include <cassert>

#ifndef __GNUC__
using namespace ploutus::os;

const char * const ploutus::os::endl = "\r\n";

ofstream::ofstream() : f_(INVALID_HANDLE_VALUE), pos_(0)
{
}
bool ofstream::is_open() const
{
    return f_ != INVALID_HANDLE_VALUE;
}
ofstream::streamoff ofstream::tellp() const
{
    return pos_;
}
void ofstream::open(const std::wstring & path, openmode m)
{
    assert(m == app);
    f_ = CreateFile(
        path.c_str(),
        GENERIC_WRITE,
        FILE_SHARE_READ,
        NULL,
        OPEN_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        NULL);
    if (f_ && m == app)
    {
        SetFilePointer(f_, 0, NULL, FILE_END);
        pos_ = GetFileSize(f_, NULL);
    }
}
void ofstream::close()
{
    CloseHandle(f_);
    f_ = INVALID_HANDLE_VALUE;
}
ofstream & ofstream::operator << (char v)
{
    DWORD written = 0;
    if (WriteFile(f_, &v, 1, &written, NULL))
    {
        pos_ += written;
    }
    return *this;
}
ofstream & ofstream::operator << (const char * v)
{
    DWORD written = 0;
    if (WriteFile(f_, v, strlen(v), &written, NULL))
    {
        pos_ += written;
    }
    return *this;
}
ofstream & ofstream::operator << (const double & v)
{
    char buf[65] = { 0 };
    sprintf(buf, "%.4lf", v);
    auto i = strlen(buf) - 1;
    for (; i >= 0 && buf[i] == '0'; --i)
    {
        buf[i] = '\0';
    }
    if (buf[i] == '.')
    {
        buf[i] = '\0';
    }
    return *this << buf;
}
ofstream & ofstream::operator << (const uint64_t & v)
{
    return *this << (std::to_string(v));
}
ofstream & ofstream::operator << (const int64_t & v)
{
    return *this << (std::to_string(v));
}
#endif
