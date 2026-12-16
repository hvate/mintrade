/*
 * 2026 Hvate
 * All rights reserved.
 *
 * cstr_copy — 往柜台/行情 SDK 的定长 char 数组字段里安全拷字符串。
 *
 * 替代 strcpy：最多拷 N-1 个字节并保证以 '\0' 结尾，超长时截断并返回 false，
 * 由调用方决定是否记日志或拒单；copy_field 截断时直接记 E 日志，用于合约/订单号等关键字段。
 * 目标必须是数组（模板推导长度），传指针编译不过。
 */
#ifndef __PLOUTUS_UTILS_CSTR_COPY__
#define __PLOUTUS_UTILS_CSTR_COPY__

#include "ploutus/log/logger_t.h"

#include <cstddef>
#include <cstring>
#include <string>

namespace ploutus
{
    namespace utils
    {
        /* 拷贝 [src, src+len) 到 dst 并补 '\0'；放不下时截断，返回 false。 */
        template <std::size_t N>
        bool copy_cstr(char (&dst)[N], const char* src, std::size_t len) noexcept
        {
            static_assert(N > 0, "destination must not be empty");
            if (src == nullptr)
            {
                dst[0] = '\0';
                return true;
            }

            const bool fits = len < N;
            const std::size_t n = fits ? len : N - 1;
            std::memmove(dst, src, n);
            dst[n] = '\0';
            return fits;
        }

        /* C 字符串版本；src 为 nullptr 时写入空串。只读到 N 字节，不要求 src 一定有结尾。 */
        template <std::size_t N>
        bool copy_cstr(char (&dst)[N], const char* src) noexcept
        {
            if (src == nullptr)
            {
                dst[0] = '\0';
                return true;
            }
            return copy_cstr(dst, src, ::strnlen(src, N));
        }

        template <std::size_t N>
        bool copy_cstr(char (&dst)[N], const std::string& src) noexcept
        {
            return copy_cstr(dst, src.data(), src.size());
        }

        /* 单个字符写成长度为 1 的字符串（如买卖方向、成交类型）。 */
        template <std::size_t N>
        bool copy_cstr(char (&dst)[N], char ch) noexcept
        {
            return copy_cstr(dst, &ch, 1);
        }

        /* 同 copy_cstr，截断时记 E 日志（字段名 + 容量 + 截断后的值）。 */
        template <std::size_t N, typename Src>
        bool copy_field(char (&dst)[N], const Src& src, const char* field)
        {
            if (copy_cstr(dst, src)) return true;
            PLOUTUS_LOGE("[cstr_copy] field truncated field={} capacity={} kept={}", field, N - 1, dst);
            return false;
        }
    } // namespace utils
} // namespace ploutus

#endif
