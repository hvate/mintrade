/*
 * 2026 Hvate
 * All rights reserved.
 */

#include <ploutus/time/calendar_time_t.h>

#include <numeric>
#include <iostream>
#include <catch.hpp>

using namespace ploutus::time;

template<typename TIME>
void profile_time(uint64_t & max, double & avg)
{
    auto last = TIME::local_time().nano_since_epoch();
    std::vector<uint64_t> perf(100000);
    for (size_t i = 0; i < perf.size(); ++i)
    {
        auto cur = TIME::local_time().nano_since_epoch();
        perf[i] = cur - last;
        last = cur;
    }
    max = *std::max_element(perf.begin(), perf.end());
    avg = std::accumulate(perf.begin(), perf.end(), 0.0) / perf.size();
}

template<typename TIME>
void profile_from_nano(uint64_t & max, double & avg)
{
    std::vector<uint64_t> perf(100000);
    for (size_t i = 0; i < perf.size(); ++i)
    {
        auto last = calendar_time_t::local_time().nano_since_epoch();
        TIME::from_nano_since_epoch(111111111);
        auto cur = calendar_time_t::local_time().nano_since_epoch();
        perf[i] = cur - last;
        last = cur;
    }
    max = *std::max_element(perf.begin(), perf.end());
    avg = std::accumulate(perf.begin(), perf.end(), 0.0) / perf.size();
}

template<typename TIME>
void profile_string(uint64_t & max, double & avg)
{
    std::vector<uint64_t> perf(100000);
    for (size_t i = 0; i < perf.size(); ++i)
    {
        auto last = calendar_time_t::local_time().nano_since_epoch();
        std::string(TIME::local_time());
        auto cur = calendar_time_t::local_time().nano_since_epoch();
        perf[i] = cur - last;
        last = cur;
    }
    max = *std::max_element(perf.begin(), perf.end());
    avg = std::accumulate(perf.begin(), perf.end(), 0.0) / perf.size();
}

TEST_CASE("calendar_time_t test", "[calendar]")
{
    calendar_time_t time("20170302T23:40:00.456");
    calendar_time_t time2("20170302", "23:40:00.456");
    calendar_time_t roundtrip = calendar_time_t::from_nano_since_epoch(time.nano_since_epoch());

    SECTION("constructors section")
    {
        REQUIRE(time.nano_since_epoch() == time2.nano_since_epoch());
        REQUIRE(roundtrip.nano_since_epoch() == time.nano_since_epoch());
    }
    SECTION("string function section")
    {
        REQUIRE(std::string(time) == "20170302T23:40:00.456000");
        REQUIRE(time.date_str() == "20170302");
        REQUIRE(time.time_str() == "23:40:00.456000");
    }
    SECTION("local_time section")
    {
        auto t1 = calendar_time_t::local_time().nano_since_epoch();
        auto t2 = calendar_time_t::local_time().nano_since_epoch();
        REQUIRE(t1 <= t2);
    }
}

TEST_CASE("calendar_time_t performance", "[hide][perf]")
{
    uint64_t max1 = 0;
    double avg1 = 0;
    profile_time<calendar_time_t>(max1, avg1);
    std::cout << "max/avg local_time is " << max1 << '/' << avg1 << "ns" << std::endl;
    profile_from_nano<calendar_time_t>(max1, avg1);
    std::cout << "max/avg from_nano is " << max1 << '/' << avg1 << "ns" << std::endl;
    profile_string<calendar_time_t>(max1, avg1);
    std::cout << "max/avg time to string is " << max1 << '/' << avg1 << "ns" << std::endl;
}
