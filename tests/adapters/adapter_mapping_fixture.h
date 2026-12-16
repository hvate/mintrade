/*
 * 2026 Hvate
 * All rights reserved.
 *
 * adapter_mapping_fixture — 柜台字段与 protobuf 之间的映射（可单测，无需链 vendor SDK）。
 */
#ifndef PLOUTUS_TESTS_ADAPTER_MAPPING_FIXTURE_H
#define PLOUTUS_TESTS_ADAPTER_MAPPING_FIXTURE_H

#include <cstring>

namespace adapter_test
{
    template<typename T>
    inline void zero_struct(T& value)
    {
        std::memset(&value, 0, sizeof(value));
    }

} // namespace adapter_test

#endif
