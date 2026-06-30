/*
 * Unit tests for ploutus::log::logger_t.
 */

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

#include <ploutus/log/logger_t.h>

#include <catch.hpp>

using namespace ploutus::log;

TEST_CASE("logger file sink writes messages", "[logger][core]")
{
    const std::string path = "logger_test_tmp.log";
    logger_t::reset(path, logger_t::level_t::INFO);
    PLOUTUS_LOGI("aaa");
    PLOUTUS_LOGI("bbb");
    logger_t::print("", logger_t::level_t::NONE);

    std::ifstream in(path);
    REQUIRE(in.is_open());
    std::stringstream ss;
    ss << in.rdbuf();
    const std::string content = ss.str();
    REQUIRE(content.find("aaa") != std::string::npos);
    REQUIRE(content.find("bbb") != std::string::npos);

    in.close();
    std::remove(path.c_str());
    logger_t::reset("", logger_t::level_t::INFO);
}
