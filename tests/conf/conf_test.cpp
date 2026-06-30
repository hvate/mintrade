/*
 * Unit tests for ploutus::conf::conf_t.
 */

#include "conf/conf_t.h"

#include <boost/filesystem.hpp>
#include <fstream>
#include <string>

#include <catch.hpp>

using namespace ploutus::conf;
namespace fs = boost::filesystem;

namespace
{
    std::wstring write_tmp_conf(const std::string& json)
    {
        const std::string path = fs::unique_path().string();
        {
            std::ofstream ofs(path);
            ofs << json;
        }

        return std::wstring(path.begin(), path.end());
    }

    std::string unique_conf_name(const char* prefix)
    {
        return std::string(prefix) + fs::unique_path().string();
    }

    void remove_tmp(const std::wstring& wpath)
    {
        std::remove(fs::path(wpath).string().c_str());
    }

} // namespace

TEST_CASE("conf reset and get", "[conf]")
{
    const std::string name = unique_conf_name("conf_reset_");
    const std::wstring file = write_tmp_conf(R"({"a": 1, "b": {"x": 10}})");

    REQUIRE(conf_t::reset(name, file) == false);
    REQUIRE(conf_t::get(name)["a"].asInt() == 1);
    REQUIRE(conf_t::get(name)["b"]["x"].asInt() == 10);

    REQUIRE(conf_t::reset(name, file) == true);
    REQUIRE(conf_t::get(name)["a"].asInt() == 1);

    remove_tmp(file);
}

TEST_CASE("conf merge inserts when missing", "[conf]")
{
    const std::string name = unique_conf_name("conf_merge_insert_");
    const std::wstring file = write_tmp_conf(R"({"foo": 1, "nested": {"k": 2}})");

    REQUIRE(conf_t::merge(name, file));
    REQUIRE(conf_t::get(name)["foo"].asInt() == 1);
    REQUIRE(conf_t::get(name)["nested"]["k"].asInt() == 2);

    remove_tmp(file);
}

TEST_CASE("conf merge deep merges when exists", "[conf]")
{
    const std::string name = unique_conf_name("conf_merge_deep_");
    const std::wstring base = write_tmp_conf(R"({"a": 1, "b": {"x": 1}})");
    const std::wstring overlay = write_tmp_conf(R"({"b": {"y": 2}, "c": 3})");

    REQUIRE(conf_t::reset(name, base) == false);
    REQUIRE(conf_t::merge(name, overlay));

    const auto& conf = conf_t::get(name);
    REQUIRE(conf["a"].asInt() == 1);
    REQUIRE(conf["b"]["x"].asInt() == 1);
    REQUIRE(conf["b"]["y"].asInt() == 2);
    REQUIRE(conf["c"].asInt() == 3);

    remove_tmp(base);
    remove_tmp(overlay);
}

TEST_CASE("conf merge returns false on load failure", "[conf]")
{
    const std::string name = unique_conf_name("conf_merge_fail_");
    const std::wstring missing = write_tmp_conf(R"({"ok": true})");
    remove_tmp(missing);

    REQUIRE_FALSE(conf_t::merge(name, missing));
}

TEST_CASE("conf dump writes non-empty file", "[conf]")
{
    const std::string name = unique_conf_name("conf_dump_");
    const std::wstring src = write_tmp_conf(R"({"dump_key": 42})");
    const std::wstring out = write_tmp_conf("{}");
    remove_tmp(out);

    REQUIRE(conf_t::reset(name, src) == false);
    conf_t::get(name).dump(out);

    std::ifstream in(fs::path(out).string());
    REQUIRE(in.is_open());
    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    REQUIRE_FALSE(content.empty());
    REQUIRE(content.find("dump_key") != std::string::npos);
    REQUIRE(content.find("42") != std::string::npos);

    remove_tmp(src);
    remove_tmp(out);
}
