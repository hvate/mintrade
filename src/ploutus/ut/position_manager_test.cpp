/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Ping Xu
 */


#include "../trade/position_manage_t.h"
#include "config_fake.h"

#include <cassert>
#include <catch.hpp>

using namespace ploutus::trade;
using namespace std;
using fake::config_t;

TEST_CASE("position_manage test", "[position_manage]")
{
    config_t::init_conf();
    
    //auto pm = position_manage_t::new_position_manager();
    //REQUIRE(pm->get_remain_margin() == 123456);
    //REQUIRE(pm->get_max_size("rb1705") == 22);
    //REQUIRE(pm->get_max_size("rb1710") == 33);
    //REQUIRE(pm->get_margin_rate("rb1705") == 0.14);
    //REQUIRE(pm->get_margin_rate("rb1710") == 0.15);
}
