/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Ping Xu
 */

#include "../../signal/algorithm_factory_t.h"
#include "../../signal/algorithm/algorithm_i.h"
#include "../../signal/algorithm/bv_t.h"
#include <cassert>
#include <catch.hpp>
#include <protobuf/market_data_t.pb.h>
#include "../config_fake.h"

using namespace ploutus::signal;
using namespace ploutus::protobuf;
using ploutus::signal::algorithm_factory_t;
using ploutus::signal::algorithm::algorithm_i;
using ploutus::signal::algorithm::bv_t;
using fake::config_t;

namespace
{
    int const nanos_per_milli = 1000000;
}

static market_data_t _init_data()
{
    market_data_t data;
    data.set_contract("rb1705");
    data.mutable_timestamps()->set_exchange(1000);
    data.mutable_timestamps()->set_dataserver(1000);
    data.set_lastprice(123.123);
    data.set_turnover(456.456);
    data.set_openinterest(789);
    auto bid = data.add_bid();
    bid->set_price(17);
    bid->set_volume(654);
    auto ask = data.add_ask();
    ask->set_price(34);
    ask->set_volume(654321);
    data.set_max_price(987654321.987654321);
    data.set_min_price(123456789.123456789);
    return data;
}


TEST_CASE("bv_test", "[bv_test]")
{
    config_t::init_conf();
    
    auto bv_calc = algorithm_factory_t::create("rb_bv_DIFF_LINEAR_SHIFT_1s");

    REQUIRE(false == false);
    REQUIRE(bv_calc->is_ready()==false);

    auto data = _init_data();
    bv_calc->process(data);
    REQUIRE(bv_calc->is_ready()==false);
    
    data.mutable_timestamps()->set_exchange(1000000000 + 1000);
    bv_calc->process(data);
    REQUIRE(bv_calc->is_ready()==true);
    REQUIRE(bv_calc->get_val()==0);

    data.mutable_timestamps()->set_exchange(2000000000 + 1000);
    bv_calc->process(data);
    REQUIRE(bv_calc->is_ready()==true);
    REQUIRE(bv_calc->get_val()==0);
    
}
