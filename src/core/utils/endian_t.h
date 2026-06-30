/*
 * 2026 Hvate
 * All rights reserved.
 *
 * endian_t — 本模块核心类型声明。
 */
#ifndef __PLOUTUS_UTILS_ENDIAN_T__
#define __PLOUTUS_UTILS_ENDIAN_T__

#include <cstdint>
#include <type_traits>

namespace ploutus
{
    namespace endian
    {
        namespace detail
        {
            template <typename T>
            inline typename std::enable_if<sizeof(T) == 1, void>::type reverse_inplace(T&)
            {
            }

            template <typename T>
            inline typename std::enable_if<sizeof(T) == 2, void>::type reverse_inplace(T& x)
            {
                x = static_cast<T>(__builtin_bswap16(static_cast<uint16_t>(x)));
            }

            template <typename T>
            inline typename std::enable_if<sizeof(T) == 4, void>::type reverse_inplace(T& x)
            {
                x = static_cast<T>(__builtin_bswap32(static_cast<uint32_t>(x)));
            }

            template <typename T>
            inline typename std::enable_if<sizeof(T) == 8, void>::type reverse_inplace(T& x)
            {
                x = static_cast<T>(__builtin_bswap64(static_cast<uint64_t>(x)));
            }
        }  // namespace detail

        template <typename T>
        inline void native_to_little_inplace(T& x)
        {
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
            detail::reverse_inplace(x);
#endif
        }

        template <typename T>
        inline void little_to_native_inplace(T& x)
        {
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
            detail::reverse_inplace(x);
#endif
        }
    }  // namespace endian
}  // namespace ploutus

#endif
