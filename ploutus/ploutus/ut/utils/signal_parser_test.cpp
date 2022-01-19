/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Ping Xu
 */

#include "../config_fake.h"
#include "../../time/calendar_time_t.h"
#include "../../utils/signal_parser_t.h"
#include <cassert>
#include <catch.hpp>

using namespace ploutus::time;
using namespace ploutus::utils;
using namespace std;
using fake::config_t;

TEST_CASE("signal_parser test", "[signal_parser]")
{
    config_t::init_conf();
    REQUIRE(signal_parser_t::get_var("rb_tv_PXDIFF_5s_SQRT")=="tv");
    REQUIRE(signal_parser_t::get_var("rb_bv_RATIO_LOG_SHIFT_5s")=="bv");
    REQUIRE(signal_parser_t::get_len("rb_bv_RATIO_LOG_SHIFT_5s")==5);
    REQUIRE(signal_parser_t::get_port("rb_bv_RATIO_LOG_SHIFT_5s")=="rb");
    REQUIRE(signal_parser_t::get_pwr("rb_bv_RATIO_LOG_SHIFT_5s")=="LOG");
    REQUIRE(signal_parser_t::get_mode("rb_bv_RATIO_LOG_SHIFT_5s")=="SHIFT");
 
}

