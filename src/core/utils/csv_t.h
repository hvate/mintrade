/*
 * 2026 Hvate
 * All rights reserved.
 *
 * csv_t — 逐行读 CSV（文件或字符串），每行按逗号切成列，按列号取 double / uint64 / 字符串。
 */
#ifndef __PLOUTUS_UTILS_CSV_T__
#define __PLOUTUS_UTILS_CSV_T__

#include <string>
#include <vector>
#include <memory>
#include <istream>
#include <boost/filesystem.hpp>
#include <boost/noncopyable.hpp>

namespace ploutus
{
    namespace utils
    {
        class csv_t: boost::noncopyable
        {
            public:
                class row_t
                {
                    public:
                        row_t();
                        explicit row_t(const std::string& line);
                        row_t(const row_t&) = default;
                        row_t& operator = (const row_t&) = default;
                        size_t col_num() const;
                        double as_double(size_t col) const;
                        uint64_t as_uint(size_t col) const;
                        std::string as_string(size_t col) const;
                        operator bool() const;

                    private:
                        bool valid_;
                        std::vector<std::string> columns_;
                };

            public:
                explicit csv_t(const boost::filesystem::path& dir);
                explicit csv_t(const std::string& str);
                row_t next_row();

            private:
                std::shared_ptr<std::istream> ifs_;
        };
    }
}

#endif
