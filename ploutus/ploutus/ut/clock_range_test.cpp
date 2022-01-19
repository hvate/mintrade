/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Ping Xu
 */

#include "../time/calendar_time_t.h"
#include "../time/clock_range_t.h"
#include <string>
#include <sstream>
#include <fstream>
#include <cassert>
#include <type_traits>
#include <chrono>
#include <catch.hpp>
#include <vector>
#include <algorithm>
#include <iostream>
#include <cstdio>
#include <boost/filesystem.hpp>

using namespace ploutus::time;
using namespace std;


namespace
{

    void profile1(uint64_t & max, double & avg)
    {
        vector<uint64_t> perf;
        perf.resize(100000);

        auto cur_time = calendar_time_t("20170304T09:15:00.000");
        clock_range_t range("09:00:00", "10:00:00");

        for (size_t i = 0; i < perf.size(); ++i)
        {
            auto last = calendar_time_t::local_time().nano_since_epoch();
            range.is_within(cur_time.nano_since_epoch());
            auto cur = calendar_time_t::local_time().nano_since_epoch();
            perf[i] = cur - last;
            last = cur;
        }
        max = *max_element(perf.begin(), perf.end());
        avg = accumulate(perf.begin(), perf.end(), 0.0) / perf.size();
    }
}


TEST_CASE("clock_range_test", "[clock_range_t]")
{
    clock_range_t range("09:00:00", "10:00:00");
    REQUIRE(range.get_start() == 32400000000000ULL);
    REQUIRE(range.get_end() == 36000000000000ULL);

    REQUIRE(range.is_within(calendar_time_t("20161211T09:15:00").nano_since_epoch()) == true);
    REQUIRE(range.is_within(calendar_time_t("20180507T10:15:00").nano_since_epoch()) == false);

}


TEST_CASE("time_range performance", "[hide][time_range_perf]")
{
    uint64_t max1;
    double avg1;
    profile1(max1, avg1);
    cout << "max/avg time_range cost(using uint64): " << max1 << '/'<< avg1 << "ns" <<endl;
}
