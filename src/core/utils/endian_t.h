/*
 * 2026 Hvate
 * All rights reserved.
 *
 * endian_t — 二进制线上格式的小端转换（Boost.Endian；EL7 上用随仓库带的副本）。
 */
#ifndef __PLOUTUS_UTILS_ENDIAN_T__
#define __PLOUTUS_UTILS_ENDIAN_T__

#include <boost/endian/conversion.hpp>

namespace ploutus
{
    namespace endian
    {
        using boost::endian::little_to_native_inplace;
        using boost::endian::native_to_little_inplace;
    } // namespace endian
} // namespace ploutus

#endif
