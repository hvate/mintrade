/* 2014 Zhenyu Wu
 * All rights reserved.
 */
#ifndef __PLOUTUS_OS_FSTREAM__
#define __PLOUTUS_OS_FSTREAM__
#include <fstream>
#ifndef __GNUC__
#include <string>
#include <cinttypes>
#include <Windows.h>
#include <fileapi.h>
#endif

namespace ploutus
{
    namespace os
    {
#ifdef __GNUC__
        using std::endl;
        typedef std::ofstream ofstream;
        typedef std::ifstream ifstream;
#else
        extern const char * const endl;
        class ofstream
        {
        public:
            typedef size_t streamoff;
            enum openmode
            {
                app
            };

        public:
            ofstream();
            bool is_open() const;
            operator bool() const
            {
                return is_open();
            }

            streamoff tellp() const;
            void open(const std::wstring & path, openmode m);
            void close();
            ofstream & operator << (char v);
            ofstream & operator << (const char * v);
            ofstream & operator << (const std::string & v)
            {
                return *this << (v.c_str());
            }
            ofstream & operator << (const double & v);
            ofstream & operator << (const uint64_t & v);
            ofstream & operator << (const int64_t & v);

        private:
            HANDLE f_;
            streamoff pos_;
        };
        using std::ifstream;
#endif
    }
}

#endif
