/*
 * 2026 Hvate
 * All rights reserved.
 *
 * ctp_config_test — 实盘入口的 CTP 账户配置：旧的单账户写法照旧，run.accounts 读出多个账户，
 * 账户之间冲突（同一 td 条目、同一账户、同一流文件目录、共用风控文件、同名策略）或多账户缺策略 / 风控文件时拒绝。
 */
#include "../../src/examples/cpp/demo_ctp_config.hpp"

#include <boost/filesystem.hpp>

#include <sys/stat.h>

#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

#include <catch.hpp>

using ploutus::examples::ctp_runtime_config_t;
using ploutus::examples::load_ctp_config_from_json;

namespace
{
    namespace fs = boost::filesystem;

    // 测试期间改环境变量，结束时恢复原值
    class env_guard_t
    {
        public:
            env_guard_t(const char* name, const char* value)
              : name_(name)
            {
                const char* old = std::getenv(name);
                had_ = old != nullptr;
                if (had_) old_ = old;

                if (value)
                {
                    setenv(name, value, 1);
                }
                else
                {
                    unsetenv(name);
                }
            }

            ~env_guard_t()
            {
                if (had_)
                {
                    setenv(name_.c_str(), old_.c_str(), 1);
                }
                else
                {
                    unsetenv(name_.c_str());
                }
            }

        private:
            std::string name_;
            std::string old_;
            bool had_ = false;
    };

    // 写一份 chmod 600 的配置文件，析构时删掉
    class config_file_t
    {
        public:
            explicit config_file_t(const std::string& json)
              : path_((fs::temp_directory_path() / fs::unique_path("ctp_config_test-%%%%-%%%%.json")).string())
            {
                std::ofstream(path_) << json;
                ::chmod(path_.c_str(), 0600);
            }

            ~config_file_t()
            {
                boost::system::error_code ec;
                fs::remove(path_, ec);
            }

            const std::string& path() const
            {
                return path_;
            }

        private:
            std::string path_;
    };

    std::string td_entry(const std::string& user, const std::string& extra = std::string())
    {
        return R"({"type": "ctp", "ip": "tcp://td", "broker": "9999", "user": ")" + user + R"(", "password": "pw")" + extra + "}";
    }

    std::string config_with(const std::string& exchanges, const std::string& run)
    {
        return R"({"exchanges": {"md_ctp": {"type": "ctp", "ip": "tcp://md", "broker": "9999", "user": "m", "password": "pw"}, )" + exchanges
            + R"(}, "run": )" + run + "}";
    }

    std::string two_tds()
    {
        return R"("td_a": )" + td_entry("u1") + R"(, "td_b": )" + td_entry("u2", R"(, "flow_path": "flow/b")");
    }

    bool load(const std::string& json, ctp_runtime_config_t& cfg, std::string& err)
    {
        env_guard_t md_key("PLOUTUS_CTP_MD_KEY", nullptr);
        env_guard_t td_key("PLOUTUS_CTP_TD_KEY", nullptr);
        config_file_t file(json);
        return load_ctp_config_from_json(file.path(), cfg, err);
    }

    std::string load_error(const std::string& json)
    {
        ctp_runtime_config_t cfg;
        std::string err;
        CHECK_FALSE(load(json, cfg, err));
        return err;
    }
}

TEST_CASE("ctp config: the single-account layout gives one account with the global strategy and risk conf", "[ctp_config]")
{
    ctp_runtime_config_t cfg;
    std::string err;
    REQUIRE(load(config_with(R"("td_ctp": )" + td_entry("u1", R"(, "flow_path": "flow/one")"), R"({"md_exchange": "md_ctp", "td_exchange": "td_ctp"})"), cfg, err));
    REQUIRE(cfg.accounts.size() == 1);
    CHECK(cfg.accounts[0].name == "td_ctp");
    CHECK(cfg.accounts[0].strategies.empty());
    CHECK(cfg.accounts[0].risk_conf.empty());
    CHECK(cfg.accounts[0].td.flow_path == "flow/one");
    CHECK(cfg.td.user == "u1");
    CHECK(cfg.md.user == "m");
}

TEST_CASE("ctp config: run.accounts lists each account with its strategies and risk conf", "[ctp_config]")
{
    ctp_runtime_config_t cfg;
    std::string err;
    const auto run = R"({"md_exchange": "md_ctp", "accounts": [
        {"td_exchange": "td_a", "strategies": ["s1", "s2"], "risk_conf": "risk_a.conf"},
        {"td_exchange": "td_b", "strategies": ["s3"], "risk_conf": "risk_b.conf"}]})";
    REQUIRE(load(config_with(two_tds(), run), cfg, err));
    REQUIRE(cfg.accounts.size() == 2);
    CHECK(cfg.accounts[0].name == "td_a");
    CHECK(cfg.accounts[0].td.user == "u1");
    CHECK(cfg.accounts[0].strategies == (std::vector<std::string>{ "s1", "s2" }));
    CHECK(cfg.accounts[0].risk_conf == "risk_a.conf");
    CHECK(cfg.accounts[1].name == "td_b");
    CHECK(cfg.accounts[1].td.flow_path == "flow/b");
    CHECK(cfg.accounts[1].strategies == (std::vector<std::string>{ "s3" }));
    CHECK(cfg.td.user == "u1");   // 只用一个账户的入口拿第一个
}

TEST_CASE("ctp config: PLOUTUS_CTP_TD_KEY picks that one account even when run.accounts is there", "[ctp_config]")
{
    env_guard_t md_key("PLOUTUS_CTP_MD_KEY", nullptr);
    env_guard_t td_key("PLOUTUS_CTP_TD_KEY", "td_b");
    config_file_t file(config_with(two_tds(), R"({"accounts": [{"td_exchange": "td_a"}]})"));
    ctp_runtime_config_t cfg;
    std::string err;
    REQUIRE(load_ctp_config_from_json(file.path(), cfg, err));
    REQUIRE(cfg.accounts.size() == 1);
    CHECK(cfg.accounts[0].name == "td_b");
}

TEST_CASE("ctp config: conflicting or incomplete accounts are rejected without naming the account ids", "[ctp_config]")
{
    const auto account = [](const std::string& td, const std::string& strategies, const std::string& risk) {
        return R"({"td_exchange": ")" + td + R"(", "strategies": )" + strategies + R"(, "risk_conf": ")" + risk + R"("})";
    };
    const auto run = [](const std::string& first, const std::string& second) { return R"({"accounts": [)" + first + ", " + second + "]}"; };

    SECTION("more than one account needs strategies and risk_conf for each")
    {
        CHECK(load_error(config_with(two_tds(), R"({"accounts": [{"td_exchange": "td_a", "strategies": ["s1"]}, {"td_exchange": "td_b", "strategies": ["s2"], "risk_conf": "b"}]})"))
            .find("risk_conf") != std::string::npos);
        CHECK(load_error(config_with(two_tds(), R"({"accounts": [{"td_exchange": "td_a", "risk_conf": "a"}, {"td_exchange": "td_b", "strategies": ["s2"], "risk_conf": "b"}]})"))
            .find("strategies") != std::string::npos);
    }

    SECTION("the same td entry twice")
    {
        CHECK(load_error(config_with(two_tds(), run(account("td_a", R"(["s1"])", "a"), account("td_a", R"(["s2"])", "b")))).find("td_a") != std::string::npos);
    }

    SECTION("two entries with the same broker and user")
    {
        const auto tds = R"("td_a": )" + td_entry("u1") + R"(, "td_b": )" + td_entry("u1");
        const auto err = load_error(config_with(tds, run(account("td_a", R"(["s1"])", "a"), account("td_b", R"(["s2"])", "b"))));
        CHECK(err.find("same broker/user") != std::string::npos);
        CHECK(err.find("u1") == std::string::npos);
    }

    SECTION("the same flow_path")
    {
        const auto tds = R"("td_a": )" + td_entry("u1", R"(, "flow_path": "flow/x/")") + R"(, "td_b": )" + td_entry("u2", R"(, "flow_path": "flow/x")");
        CHECK(load_error(config_with(tds, run(account("td_a", R"(["s1"])", "a"), account("td_b", R"(["s2"])", "b")))).find("flow_path") != std::string::npos);
    }

    SECTION("a shared risk conf")
    {
        CHECK(load_error(config_with(two_tds(), run(account("td_a", R"(["s1"])", "same"), account("td_b", R"(["s2"])", "same")))).find("shared") != std::string::npos);
    }

    SECTION("one strategy on two accounts")
    {
        CHECK(load_error(config_with(two_tds(), run(account("td_a", R"(["s1"])", "a"), account("td_b", R"(["s1"])", "b")))).find("s1") != std::string::npos);
    }

    SECTION("malformed entries")
    {
        CHECK(load_error(config_with(two_tds(), R"({"accounts": []})")).find("non-empty") != std::string::npos);
        CHECK(load_error(config_with(two_tds(), R"({"accounts": [{"td_exchange": "td_x"}]})")).find("td_x") != std::string::npos);
        CHECK(load_error(config_with(two_tds(), R"({"accounts": [{"strategies": ["s1"]}]})")).find("td_exchange") != std::string::npos);
        CHECK(load_error(config_with(two_tds(), R"({"accounts": [{"td_exchange": "td_a", "strategies": "s1"}]})")).find("array") != std::string::npos);
        CHECK(load_error(config_with(two_tds(), R"({"accounts": [{"td_exchange": "td_a", "strategies": [""]}]})")).find("empty") != std::string::npos);
    }
}
