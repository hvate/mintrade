/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Ping Xu
 */

#include "../../utils/risk_parser_t.h"
#include "../config_fake.h"
#include <cassert>
#include <catch.hpp>

using namespace ploutus::utils;
using namespace std;
using fake::config_t;

TEST_CASE("risk_parser test", "[risk_parser]")
{

    config_t::init_conf();
    REQUIRE(risk_parser_t::get_double_param("total_margin")==123456);
    auto max_size = risk_parser_t::get_map_param("max_size");
    REQUIRE(max_size["rb"]==22);
    REQUIRE(max_size["rb1"]==33);

    auto margin_rate = risk_parser_t::get_map_param("margin");
    REQUIRE(margin_rate["rb"]==0.14);
    REQUIRE(margin_rate["rb1"]==0.15);
}
