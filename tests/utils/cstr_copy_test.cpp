/*
 * Tests for ploutus::utils::copy_cstr / copy_field.
 */
#include <ploutus/utils/cstr_copy.h>

#include <catch.hpp>
#include <cstring>
#include <string>

using ploutus::utils::copy_cstr;
using ploutus::utils::copy_field;

TEST_CASE("copy_cstr copies and terminates when it fits", "[utils][cstr_copy]")
{
    char dst[8];
    std::memset(dst, 'x', sizeof(dst));
    REQUIRE(copy_cstr(dst, std::string("rb1705")));
    REQUIRE(std::string(dst) == "rb1705");

    REQUIRE(copy_cstr(dst, "ok"));
    REQUIRE(std::string(dst) == "ok");

    // 恰好 N-1 个字符
    REQUIRE(copy_cstr(dst, "1234567"));
    REQUIRE(std::string(dst) == "1234567");
}

TEST_CASE("copy_cstr truncates instead of overflowing", "[utils][cstr_copy]")
{
    struct
    {
        char field[4];
        char guard[4];
    } data;
    std::memset(&data, 'g', sizeof(data));

    REQUIRE_FALSE(copy_cstr(data.field, std::string("rb1705")));
    REQUIRE(std::string(data.field) == "rb1");
    REQUIRE(std::string(data.guard, sizeof(data.guard)) == "gggg");

    REQUIRE_FALSE(copy_field(data.field, "abcdef", "field"));
    REQUIRE(std::string(data.field) == "abc");
    REQUIRE(std::string(data.guard, sizeof(data.guard)) == "gggg");
}

TEST_CASE("copy_cstr handles single chars, null and unterminated sources", "[utils][cstr_copy]")
{
    char side[2];
    REQUIRE(copy_cstr(side, 'B'));
    REQUIRE(std::string(side) == "B");

    char dst[4] = "abc";
    const char* null_src = nullptr;
    REQUIRE(copy_cstr(dst, null_src));
    REQUIRE(dst[0] == '\0');

    // 源是不带 '\0' 的定长数组：只读 N 个字节，结果截断
    const char raw[6] = {'a', 'b', 'c', 'd', 'e', 'f'};
    REQUIRE_FALSE(copy_cstr(dst, static_cast<const char*>(raw)));
    REQUIRE(std::string(dst) == "abc");
}
