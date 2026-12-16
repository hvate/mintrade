/*
 * Tests for ploutus::utils::gbk_to_utf8.
 */
#include <ploutus/utils/gbk_to_utf8.h>

#include <catch.hpp>
#include <algorithm>
#include <string>
#include <thread>

using ploutus::utils::gbk_to_utf8;

namespace
{
    // CTP 常见的错误信息，GBK 编码
    const char* const k_gbk_error = "\xB4\xED\xCE\xF3";                                                   // 错误
    const char* const k_gbk_field = "CTP:" "\xB1\xA8\xB5\xA5\xD7\xD6\xB6\xCE\xD3\xD0\xCE\xF3";          // CTP:报单字段有误
} // namespace

TEST_CASE("gbk_to_utf8 returns ascii text unchanged", "[utils][gbk_to_utf8]")
{
    REQUIRE(gbk_to_utf8(std::string_view("CTP:No Error")) == "CTP:No Error");
    REQUIRE(gbk_to_utf8(std::string_view()).empty());
}

TEST_CASE("gbk_to_utf8 converts CTP error messages", "[utils][gbk_to_utf8]")
{
    REQUIRE(gbk_to_utf8(std::string_view(k_gbk_error)) == "错误");
    REQUIRE(gbk_to_utf8(std::string_view(k_gbk_field)) == "CTP:报单字段有误");
}

TEST_CASE("gbk_to_utf8 reads at most the array length of an SDK field", "[utils][gbk_to_utf8]")
{
    // 和 CThostFtdcRspInfoField::ErrorMsg 一样的定长数组
    char msg[81] = {};
    std::copy(k_gbk_field, k_gbk_field + std::char_traits<char>::length(k_gbk_field), msg);
    REQUIRE(gbk_to_utf8(msg) == "CTP:报单字段有误");

    // 柜台把数组写满、没有 '\0'：只读 4 个字节
    struct
    {
        char text[4] = { '\xB4', '\xED', '\xCE', '\xF3' };
        char next[4] = { 'x', 'x', 'x', '\0' };
    } full;
    REQUIRE(gbk_to_utf8(full.text) == "错误");
}

TEST_CASE("gbk_to_utf8 returns invalid text unchanged and recovers", "[utils][gbk_to_utf8]")
{
    // 末尾只有半个双字节字符
    const std::string truncated = "ab\xB4";
    REQUIRE(gbk_to_utf8(std::string_view(truncated)) == truncated);

    // 同一线程失败之后照常转换
    REQUIRE(gbk_to_utf8(std::string_view(k_gbk_error)) == "错误");
}

TEST_CASE("gbk_to_utf8 works on every thread", "[utils][gbk_to_utf8]")
{
    std::string converted[2];
    std::thread first([&] { converted[0] = gbk_to_utf8(std::string_view(k_gbk_error)); });
    std::thread second([&] { converted[1] = gbk_to_utf8(std::string_view(k_gbk_field)); });
    first.join();
    second.join();
    REQUIRE(converted[0] == "错误");
    REQUIRE(converted[1] == "CTP:报单字段有误");
}
