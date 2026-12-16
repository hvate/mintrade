/*
 * 2026 Hvate
 * All rights reserved.
 *
 * json_test — ploutus::json（simdjson 封装）：取值沿用 jsoncpp 的转换与默认值规则，
 * 键名按字典序、重复键后者覆盖，兼容 BOM / 注释 / 末尾逗号，写出的 JSON 能原样读回，深度合并规则同 conf_t。
 */
#include <ploutus/json/json.h>

#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

#include <catch.hpp>

namespace json = ploutus::json;

namespace
{
    json::document_t parse(const std::string& text)
    {
        json::document_t doc;
        REQUIRE(doc.parse_string(text));
        return doc;
    }
}

TEST_CASE("json accessors use defaults for missing and null values", "[json]")
{
    const auto doc = parse(R"({"i": 7, "n": null, "o": {"k": 1}, "a": [1, 2]})");
    const json::element_t root = doc.root();

    CHECK(json::as_int(root["i"]) == 7);
    CHECK(json::as_int(root["missing"]) == 0);
    CHECK(json::as_int(root["missing"], -1) == -1);
    CHECK(json::as_int(root["n"], 5) == 5);
    CHECK(json::as_string(root["missing"], "x") == "x");
    CHECK(json::as_double(root["o"]["missing"], 1.5) == 1.5);
    CHECK(json::as_int(root["missing"]["deeper"], 3) == 3);
    CHECK(json::as_int(root["a"].at(5), 9) == 9);

    CHECK(json::is_null(root["missing"]));
    CHECK(json::is_null(root["n"]));
    CHECK_FALSE(json::is_null(root["i"]));
    CHECK(json::has(root, "n"));
    CHECK_FALSE(json::has(root, "missing"));
    CHECK_FALSE(json::has(root["i"], "k"));
    CHECK_FALSE(json::has(root["missing"], "k"));
    CHECK(json::is_object(root["o"]));
    CHECK(json::is_array(root["a"]));
    CHECK_FALSE(json::is_array(root["missing"]));
}

TEST_CASE("json conversions follow jsoncpp rules", "[json]")
{
    const auto doc = parse(R"({"real": 2.9, "neg": -2.9, "whole": 2.0, "t": true, "f": false, "big": 3000000000,
        "huge": 18446744073709551615, "s": "12", "small": 0.1, "exp": 1e20})");
    const json::element_t root = doc.root();

    // 实数转整数截断；bool 当 1/0
    CHECK(json::as_int(root["real"]) == 2);
    CHECK(json::as_int(root["neg"]) == -2);
    CHECK(json::as_int(root["t"]) == 1);
    CHECK(json::as_int64(root["f"]) == 0);
    CHECK(json::as_double(root["t"]) == 1.0);
    CHECK(json::as_bool(root["real"]));
    CHECK_FALSE(json::as_bool(root["f"]));
    CHECK(json::as_int64(root["big"]) == 3000000000LL);
    CHECK(json::as_uint64(root["huge"]) == std::numeric_limits<uint64_t>::max());
    CHECK(json::as_double(root["big"]) == 3000000000.0);

    // 数值和 bool 转字符串；实数没有小数点时补 ".0"
    CHECK(json::as_string(root["big"]) == "3000000000");
    CHECK(json::as_string(root["whole"]) == "2.0");
    CHECK(json::as_string(root["real"]) == "2.9");
    CHECK(json::as_string(root["small"]) == "0.1");
    CHECK(json::as_string(root["t"]) == "true");
    CHECK(json::as_string(root["exp"]) == "1e+20");

    // 超出范围、字符串转数值、对象转标量都抛异常
    CHECK_THROWS_AS(json::as_int(root["big"]), const std::runtime_error&);
    CHECK_THROWS_AS(json::as_int64(root["huge"]), const std::runtime_error&);
    CHECK_THROWS_AS(json::as_uint64(root["neg"]), const std::runtime_error&);
    CHECK_THROWS_AS(json::as_int(root["exp"]), const std::runtime_error&);
    CHECK_THROWS_AS(json::as_int(root["s"]), const std::runtime_error&);
    CHECK_THROWS_AS(json::as_double(root["s"]), const std::runtime_error&);
    CHECK_THROWS_AS(json::as_string(root), const std::runtime_error&);

    // 对非对象取键：jsoncpp 抛 LogicError，这里抛 runtime_error
    CHECK_THROWS_AS(json::as_int(root["s"]["x"]), const std::runtime_error&);
    CHECK_THROWS_AS(json::member_names(root["s"]), const std::runtime_error&);
}

TEST_CASE("json member names are sorted and items follow key order", "[json]")
{
    const auto doc = parse(R"({"b": 2, "c": 3, "a": 1, "list": [30, 10, 20]})");
    const json::element_t root = doc.root();

    CHECK(json::member_names(root) == std::vector<std::string>({ "a", "b", "c", "list" }));
    CHECK(json::member_names(root["missing"]).empty());
    CHECK(json::size(root) == 4);
    CHECK(json::size(root["list"]) == 3);
    CHECK(json::size(root["a"]) == 0);

    std::vector<int64_t> values;
    for (const auto& item : json::items(root["list"])) values.push_back(json::as_int64(item));
    CHECK(values == std::vector<int64_t>({ 30, 10, 20 }));

    const auto object_values = json::items(root);
    REQUIRE(object_values.size() == 4);
    CHECK(json::as_int(object_values[0]) == 1);
    CHECK(json::as_int(object_values[2]) == 3);
    CHECK(json::items(root["a"]).empty());
    CHECK(json::items(root["missing"]).empty());
}

TEST_CASE("json duplicate keys keep the last value like jsoncpp", "[json]")
{
    const auto doc = parse(R"({"k": 1, "nested": {"x": "first", "x": "last"}, "k": 2, "list": [{"y": 1, "y": 3}]})");
    const json::element_t root = doc.root();

    CHECK(json::as_int(root["k"]) == 2);
    CHECK(json::as_string(root["nested"]["x"]) == "last");
    CHECK(json::as_int(root["list"].at(0)["y"]) == 3);
    CHECK(json::member_names(root) == std::vector<std::string>({ "k", "list", "nested" }));
    CHECK(json::size(root["nested"]) == 1);
}

TEST_CASE("json reader accepts BOM, comments and trailing commas", "[json]")
{
    const auto doc = parse("\xEF\xBB\xBF{\n"
        "  // 行注释\n"
        "  \"url\": \"tcp://127.0.0.1:1\", /* 块注释 */\n"
        "  \"text\": \"a /* not a comment */ b // still text\",\n"
        "  \"quote\": \"say \\\"hi\\\" // x\",\n"
        "  \"list\": [1, 2, ],\n"
        "}\n");
    const json::element_t root = doc.root();

    CHECK(json::as_string(root["url"]) == "tcp://127.0.0.1:1");
    CHECK(json::as_string(root["text"]) == "a /* not a comment */ b // still text");
    CHECK(json::as_string(root["quote"]) == "say \"hi\" // x");
    CHECK(json::size(root["list"]) == 2);
}

TEST_CASE("json parse failure keeps the previous document", "[json]")
{
    json::document_t doc;
    CHECK(json::is_object(doc.root()));
    CHECK(json::size(doc.root()) == 0);

    REQUIRE(doc.parse_string(R"({"v": 1})"));
    CHECK_FALSE(doc.parse_string(R"({"v": 2} trailing)"));
    CHECK_FALSE(doc.error().empty());
    CHECK_FALSE(doc.parse_string(R"({"v": /* open)"));
    CHECK_FALSE(doc.parse_file("/nonexistent/ploutus_json_test.json"));
    CHECK(json::as_int(doc.root()["v"]) == 1);

    // 移动后元素仍然有效：解析器在堆上，地址不变
    json::document_t moved(std::move(doc));
    CHECK(json::as_int(moved.root()["v"]) == 1);
}

TEST_CASE("json writer escapes strings and round-trips values", "[json]")
{
    json::writer_t w;
    w.begin_object()
        .field("quote", std::string("a\"b\\c"))
        .field("control", std::string("line\nnext\ttab\x01"))
        .field("utf8", "中文")
        .field("int", -3)
        .field("uint", static_cast<uint64_t>(18446744073709551615ULL))
        .field("real", 0.1)
        .field("whole", 2.0)
        .field("flag", true)
        .key("none").null()
        .key("nan").value(std::nan(""))
        .key("list").begin_array().value(1).value("x").begin_object().end_object().begin_array().end_array().end_array()
        .end_object();

    CHECK(w.str().find("\"control\":\"line\\nnext\\ttab\\u0001\"") != std::string::npos);
    CHECK(w.str().find("\"real\":0.1,") != std::string::npos);
    CHECK(w.str().find("\"whole\":2.0,") != std::string::npos);
    CHECK(w.str().find("\"nan\":null") != std::string::npos);
    CHECK(w.str().find("\"list\":[1,\"x\",{},[]]") != std::string::npos);

    const auto doc = parse(w.str());
    const json::element_t root = doc.root();
    CHECK(json::as_string(root["quote"]) == "a\"b\\c");
    CHECK(json::as_string(root["control"]) == "line\nnext\ttab\x01");
    CHECK(json::as_string(root["utf8"]) == "中文");
    CHECK(json::as_int(root["int"]) == -3);
    CHECK(json::as_uint64(root["uint"]) == 18446744073709551615ULL);
    CHECK(json::as_double(root["real"]) == 0.1);
    CHECK(json::as_bool(root["flag"]));
    CHECK(json::is_null(root["none"]));

    // 写回的文本（紧凑、带缩进两种）再读一遍，值不变、键按字典序
    for (const bool styled : { false, true })
    {
        const std::string text = json::to_json(root, styled);
        const auto again = parse(text);
        CHECK(json::to_json(again.root()) == json::to_json(root));
        CHECK(json::member_names(again.root()) == json::member_names(root));
    }
    CHECK(json::to_json(root["list"], true) == "[ 1, \"x\", {}, [] ]\n");
    CHECK(json::to_json(root["missing"]) == "null");
}

TEST_CASE("json merge follows conf_t deep merge rules", "[json]")
{
    const auto base = parse(R"({"a": 1, "obj": {"x": 1, "y": 2}, "replace": {"k": 1}, "list": [1]})");
    const auto overlay = parse(R"({"obj": {"y": 20, "z": 30}, "replace": 5, "list": [2, 3], "new": "n"})");

    const auto merged = parse(json::merged_json(base.root(), overlay.root()));
    const json::element_t root = merged.root();
    CHECK(json::as_int(root["a"]) == 1);
    CHECK(json::as_int(root["obj"]["x"]) == 1);
    CHECK(json::as_int(root["obj"]["y"]) == 20);
    CHECK(json::as_int(root["obj"]["z"]) == 30);
    CHECK(json::as_int(root["replace"]) == 5);
    CHECK(json::size(root["list"]) == 2);
    CHECK(json::as_string(root["new"]) == "n");

    // 有一边不是对象：保持 base 不变
    const auto array_overlay = parse("[1, 2]");
    CHECK(json::merged_json(base.root(), array_overlay.root()) == json::to_json(base.root()));
}
