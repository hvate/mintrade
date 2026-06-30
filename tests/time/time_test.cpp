/*
 * Unit tests for ploutus::time::calendar_time_t.
 */

#include "db/entry_i.h"

#include <ploutus/time/calendar_time_t.h>

#include <catch.hpp>
#include <iostream>
#include <numeric>

using ploutus::db::entry_i;
using namespace ploutus::time;

namespace
{
    struct test_entry_t : entry_i
    {
        using entry_i::entry_i;
        void do_emit(ploutus::i::serializer_i&) const override {}
        void do_absorb(ploutus::i::deserializer_i&) override {}
    };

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
} // namespace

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

    SECTION("comparison operators section")
    {
        calendar_time_t t_a("20170302T23:40:00.456");
        calendar_time_t t_b("20170302", "23:40:00.456");
        calendar_time_t early("20170302T23:40:00.456");
        calendar_time_t late("20170303T23:40:00.456");
        calendar_time_t t0("20170302T23:40:00.456");
        calendar_time_t t1("20170302T23:40:01.456");
        calendar_time_t roundtrip = calendar_time_t::from_nano_since_epoch(t_a.nano_since_epoch());

        REQUIRE(t_a == t_b);
        REQUIRE_FALSE(t_a < t_b);
        REQUIRE_FALSE(t_a > t_b);

        REQUIRE(early < late);
        REQUIRE(late > early);
        REQUIRE_FALSE(early == late);

        REQUIRE(t0 < t1);
        REQUIRE(t1 > t0);
        REQUIRE_FALSE(t0 == t1);

        REQUIRE(t_a == roundtrip);
    }

    SECTION("entry_i time equality section")
    {
        using ploutus::db::entry_i;
        calendar_time_t t1("20170302T23:40:00.456");
        calendar_time_t t2("20170302", "23:40:00.456");
        calendar_time_t t3("20170302T23:40:01.456");
        test_entry_t e1(t1), e2(t2), e3(t3);

        REQUIRE(e1 == e2);
        REQUIRE_FALSE(e1 == e3);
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
