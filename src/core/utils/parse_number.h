/*
 * 2026 Hvate
 * All rights reserved.
 *
 * parse_number — 严格的字符串转数字（配置、CSV、命令行参数）。
 *
 * 与 std::stod / std::stoi 的区别：
 *   - 整个字符串（去掉首尾空白后）必须都是数字，"12abc" 会被拒绝而不是读成 12；
 *   - 失败时抛 std::invalid_argument，消息里带字段名和原始值，方便定位是哪一项写错了；
 *   - 浮点数拒绝 NaN / Inf，整数拒绝越界，无符号拒绝负号。
 */
#ifndef __PLOUTUS_UTILS_PARSE_NUMBER__
#define __PLOUTUS_UTILS_PARSE_NUMBER__

#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <stdexcept>
#include <string>

namespace ploutus
{
    namespace utils
    {
        namespace detail
        {
            [[noreturn]] inline void throw_bad_number(const std::string& field, const std::string& text, const char* expect)
            {
                throw std::invalid_argument(field + ": expected " + expect + ", got '" + text + "'");
            }

            inline std::string trim_blank(const std::string& text)
            {
                const auto first = text.find_first_not_of(" \t\r\n");
                if (first == std::string::npos)
                {
                    return std::string();
                }
                const auto last = text.find_last_not_of(" \t\r\n");
                return text.substr(first, last - first + 1);
            }
        } // namespace detail

        inline double parse_double(const std::string& text, const std::string& field)
        {
            const std::string s = detail::trim_blank(text);
            if (s.empty())
            {
                detail::throw_bad_number(field, text, "a number");
            }

            char* end = nullptr;
            errno = 0;
            const double value = std::strtod(s.c_str(), &end);
            if (end != s.c_str() + s.size() || errno == ERANGE || !std::isfinite(value))
            {
                detail::throw_bad_number(field, text, "a finite number");
            }
            return value;
        }

        inline int64_t parse_int64(const std::string& text, const std::string& field)
        {
            const std::string s = detail::trim_blank(text);
            if (s.empty())
            {
                detail::throw_bad_number(field, text, "an integer");
            }

            char* end = nullptr;
            errno = 0;
            const long long value = std::strtoll(s.c_str(), &end, 10);
            if (end != s.c_str() + s.size() || errno == ERANGE)
            {
                detail::throw_bad_number(field, text, "an integer");
            }
            return static_cast<int64_t>(value);
        }

        inline int parse_int(const std::string& text, const std::string& field)
        {
            const int64_t value = parse_int64(text, field);
            if (value < std::numeric_limits<int>::min() || value > std::numeric_limits<int>::max())
            {
                detail::throw_bad_number(field, text, "an int");
            }
            return static_cast<int>(value);
        }

        inline uint64_t parse_uint64(const std::string& text, const std::string& field)
        {
            const std::string s = detail::trim_blank(text);
            // strtoull 会把 "-1" 当成 2^64-1，先拒绝负号
            if (s.empty() || s[0] == '-')
            {
                detail::throw_bad_number(field, text, "a non-negative integer");
            }

            char* end = nullptr;
            errno = 0;
            const unsigned long long value = std::strtoull(s.c_str(), &end, 10);
            if (end != s.c_str() + s.size() || errno == ERANGE)
            {
                detail::throw_bad_number(field, text, "a non-negative integer");
            }
            return static_cast<uint64_t>(value);
        }
    } // namespace utils
} // namespace ploutus

#endif
