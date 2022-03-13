/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Ping Xu
 */

#include "../../utils/symbol_parser_t.h"
#include "../config_fake.h"
#include <cassert>
#include <catch.hpp>

using namespace ploutus::utils;
using namespace std;
using fake::config_t;

TEST_CASE("symbol_parser test", "[symbol_parser]")
{
    config_t::init_conf();
    REQUIRE(symbol_parser_t::get_ticksize("rb")==17);
    REQUIRE(symbol_parser_t::get_commission_rate("rb")==0.0000111);
    REQUIRE(symbol_parser_t::get_commission_mode("rb")=="percentage");
    REQUIRE(symbol_parser_t::get_multiplier("rb")==19);
    REQUIRE(symbol_parser_t::get_contract("rb")=="rb1705");

    REQUIRE(symbol_parser_t::get_ticksize("rb1")==23);
    REQUIRE(symbol_parser_t::get_commission_rate("rb1")==2.222);
    REQUIRE(symbol_parser_t::get_commission_mode("rb1")=="fixed");
    REQUIRE(symbol_parser_t::get_multiplier("rb1")==27);
    REQUIRE(symbol_parser_t::get_contract("rb1")=="rb1710");
}
