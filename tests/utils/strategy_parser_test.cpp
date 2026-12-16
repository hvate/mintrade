/*
 * Unit tests for ploutus::utils::strategy_parser_t.
 */

#include "config_fake.h"

#include <ploutus/time/calendar_time_t.h>
#include <ploutus/utils/strategy_parser_t.h>

#include <catch.hpp>
#include <numeric>
#include <stdexcept>

using namespace ploutus::time;
using namespace ploutus::utils;
using namespace std;
using fake::config_t;

namespace
{
    void profile(uint64_t& max, double& avg)
    {
        config_t::init_conf();

        vector<uint64_t> perf;
        perf.resize(100000);
        auto nano = calendar_time_t("20160212T13:45:02.111").nano_since_epoch();
        for (size_t i = 0; i < perf.size(); ++i)
        {
            auto last = calendar_time_t::local_time().nano_since_epoch();
            auto cur = calendar_time_t::local_time().nano_since_epoch();
            perf[i] = cur - last;
            last = cur;
        }

        max = *std::max_element(perf.begin(), perf.end());
        avg = std::accumulate(perf.begin(), perf.end(), 0.0) / perf.size();
    }

} // namespace

TEST_CASE("strategy_parser test", "[strategy_parser]")
{
    config_t::init_conf();
    REQUIRE(strategy_parser_t::get_int_param("rb.1", "freeze_seconds") == 300);
    REQUIRE(strategy_parser_t::get_string_param("rb.1", "trade_symbol") == "rb");

    auto signals = strategy_parser_t::get_map_param("rb.1", "signals");
    REQUIRE(signals["rb_bv_DIFF_LOG_AVG_5s"]==0.13440982337196594);
    REQUIRE(signals.size()==9);
}

TEST_CASE("strategy_parser require_param fails fast on missing param", "[strategy_parser]")
{
    config_t::init_conf();
    REQUIRE_NOTHROW(strategy_parser_t::require_param("rb.1", "freeze_seconds"));
    REQUIRE_THROWS_AS(strategy_parser_t::require_param("rb.1", "nonexistent_param"), const std::runtime_error&);
}

TEST_CASE("strategy_parser performance", "[hide][perf]")
{
        uint64_t max;
        double avg;
        profile(max, avg);
        cout << "max/avg strategy_parser check is " << max << '/'<< avg << "ns" <<endl;
}
