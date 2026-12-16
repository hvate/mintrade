/*
 * Unit tests for ploutus::log::logger_t.
 */

#include <cstdio>
#include <string>
#include <fstream>
#include <sstream>

#include <ploutus/log/logger_t.h>

#include <catch.hpp>

using namespace ploutus::log;

namespace
{
    bool wait_for_log_content(const std::string& path, const std::string& needle)
    {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
        while (std::chrono::steady_clock::now() < deadline)
        {
            std::ifstream in(path);
            std::stringstream ss;
            ss << in.rdbuf();
            if (ss.str().find(needle) != std::string::npos) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        return false;
    }
}


TEST_CASE("logger file sink writes messages", "[logger][core]")
{
    const std::string path = "logger_test_tmp.log";
    logger_t::reset(path, logger_t::level_t::INFO);
    PLOUTUS_LOGI("aaa");
    PLOUTUS_LOGI("bbb");
    logger_t::print("", logger_t::level_t::NONE);

    REQUIRE(wait_for_log_content(path, "aaa"));
    REQUIRE(wait_for_log_content(path, "bbb"));

    std::remove(path.c_str());
    logger_t::reset("", logger_t::level_t::INFO);
}

TEST_CASE("logger macros evaluate arguments only when the level is enabled", "[logger][core]")
{
    const std::string path = "logger_level_test_tmp.log";
    int evaluated = 0;
    const auto count = [&evaluated] { return ++evaluated; };

    // 默认 INFO：debug 的参数不求值
    logger_t::reset(path, logger_t::level_t::INFO);
    PLOUTUS_LOGD("[logger_test] debug n={}", count());
    REQUIRE(evaluated == 0);
    PLOUTUS_LOGI("[logger_test] info n={}", count());
    REQUIRE(evaluated == 1);

    // ERRO：info / warn 的参数也不求值
    logger_t::reset(path, logger_t::level_t::ERRO);
    PLOUTUS_LOGI("[logger_test] info n={}", count());
    PLOUTUS_LOGW("[logger_test] warn n={}", count());
    REQUIRE(evaluated == 1);
    PLOUTUS_LOGE("[logger_test] error n={}", count());
    REQUIRE(evaluated == 2);

    // VERB：debug 照常求值并输出
    logger_t::reset(path, logger_t::level_t::VERB);
    PLOUTUS_LOGD("[logger_test] debug marker n={}", count());
    REQUIRE(evaluated == 3);
    logger_t::print("", logger_t::level_t::NONE);
    REQUIRE(wait_for_log_content(path, "debug marker n=3"));

    // 宏仍是 void 表达式：可以放进三目、if 不加花括号
    evaluated > 0 ? PLOUTUS_LOGD("[logger_test] branch") : PLOUTUS_LOGI("[logger_test] other branch");
    if (evaluated > 0) PLOUTUS_LOGD("[logger_test] if branch");
    else PLOUTUS_LOGI("[logger_test] else branch");

    std::remove(path.c_str());
    logger_t::reset("", logger_t::level_t::INFO);
}
