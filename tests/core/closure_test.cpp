/*
 * Unit tests for ploutus::utils::closure_t.
 */

#include <catch.hpp>
#include <ploutus/utils/closure_t.h>

using namespace ploutus::utils;

namespace
{
    class functor_t
    {
        public:
            int8_t func(void* a, uint16_t b)
            {
                REQUIRE((uintptr_t)(a) == 0x12345678);
                REQUIRE(b == 0x1234);
                return int8_t(0x21);
            }
    };
    typedef int8_t (*func_t)(void*, uint16_t);

} // namespace

TEST_CASE("closure test", "[closure]")
{
    functor_t f;
    closure_t c(
            &ffi_type_sint8,
            {&ffi_type_pointer, &ffi_type_uint16},
            [](ffi_cif*, void* ret, void** args, void* user)
            {
                *(int8_t*)(ret) =
                ((functor_t*)(user))->func(
                        *(void**)(args[0]),
                        *(uint16_t*)(args[1]));
            },
            &f);
    REQUIRE(((func_t)(c.get_raw()))((void*)0x12345678, 0x1234) == 0x21);
}
