/*
 * alert_center_t：节流、被省掉的条数、最近告警、出口异常隔离、JSONL 出口。
 */

#include <ploutus/monitor/alert_center_t.h>

#include <chrono>
#include <cstdio>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#include <unistd.h>
#include <catch.hpp>

using namespace std;
using namespace std::chrono_literals;
using namespace ploutus::monitor;

namespace
{
    // 记下收到的每条告警
    class capture_sink_t final : public alert_sink_i
    {
        public:
            void on_alert(const alert_t& alert) override { alerts.push_back(alert); }

            vector<alert_t> alerts;
    };

    class throwing_sink_t final : public alert_sink_i
    {
        public:
            void on_alert(const alert_t&) override { throw runtime_error("sink down"); }
    };

    string temp_path(const string& name)
    {
        return "/tmp/ploutus_alert_test_" + to_string(::getpid()) + "_" + name + ".jsonl";
    }
} // namespace

TEST_CASE("alert center throttles the same source and code and reports suppressed count", "[alert]")
{
    alert_center_t center;
    auto sink = make_shared<capture_sink_t>();
    center.add_sink(sink);
    center.set_throttle(50ms);

    CHECK(center.raise(severity_t::critical, "ts:a", "td_disconnected", "first"));
    CHECK_FALSE(center.raise(severity_t::critical, "ts:a", "td_disconnected", "dup 1"));
    CHECK_FALSE(center.raise(severity_t::critical, "ts:a", "td_disconnected", "dup 2"));
    // 不同 code、不同 source 各自节流
    CHECK(center.raise(severity_t::info, "ts:a", "td_logged_in", "other code"));
    CHECK(center.raise(severity_t::critical, "ts:b", "td_disconnected", "other source"));
    CHECK(center.raised() == 3u);
    CHECK(center.throttled() == 2u);

    this_thread::sleep_for(60ms);
    CHECK(center.raise(severity_t::critical, "ts:a", "td_disconnected", "after window"));

    REQUIRE(sink->alerts.size() == 4u);
    CHECK(sink->alerts[0].message == "first");
    CHECK(sink->alerts[0].suppressed == 0u);
    CHECK(sink->alerts[0].severity == severity_t::critical);
    CHECK(sink->alerts[0].time_ns > 0u);
    CHECK(sink->alerts[3].message == "after window");
    CHECK(sink->alerts[3].suppressed == 2u);   // 窗口里省掉的两条

    // 关掉节流后每条都送
    center.set_throttle(0ms);
    CHECK(center.raise(severity_t::warning, "md_merger", "md_source_silent", "x"));
    CHECK(center.raise(severity_t::warning, "md_merger", "md_source_silent", "y"));
    CHECK(sink->alerts.size() == 6u);
}

TEST_CASE("alert center keeps the latest alerts, survives a throwing sink and resets", "[alert]")
{
    // 前一个出口抛异常不影响后面的出口
    {
        alert_center_t center;
        auto thrower = make_shared<throwing_sink_t>();
        auto sink = make_shared<capture_sink_t>();
        center.add_sink(thrower);
        center.add_sink(sink);
        CHECK(center.raise(severity_t::warning, "strategy:s", "c", "x"));
        CHECK(sink->alerts.size() == 1u);
        CHECK(center.recent().size() == 1u);
    }

    alert_center_t center;
    center.set_throttle(0ms);
    auto sink = make_shared<capture_sink_t>();
    center.add_sink(sink);

    const size_t total = alert_center_t::k_recent_capacity + 10;
    for (size_t i = 0; i < total; ++i)
    {
        CHECK(center.raise(severity_t::info, "strategy:s", "c", to_string(i)));
    }
    CHECK(sink->alerts.size() == total);

    const auto recent = center.recent();
    REQUIRE(recent.size() == alert_center_t::k_recent_capacity);
    CHECK(recent.front().message == "10");
    CHECK(recent.back().message == to_string(total - 1));

    center.remove_sink(sink);
    center.raise(severity_t::info, "strategy:s", "c", "after remove");
    CHECK(sink->alerts.size() == total);

    center.reset();
    CHECK(center.recent().empty());
    CHECK(center.raised() == 0u);
    CHECK(center.throttled() == 0u);
}

TEST_CASE("jsonl alert sink escapes text and appends one line per alert", "[alert]")
{
    CHECK(jsonl_alert_sink_t::escape("plain") == "plain");
    CHECK(jsonl_alert_sink_t::escape("a\"b\\c") == "a\\\"b\\\\c");
    CHECK(jsonl_alert_sink_t::escape("l1\nl2\tx\r") == "l1\\nl2\\tx\\r");
    CHECK(jsonl_alert_sink_t::escape(string("\x01", 1)) == "\\u0001");
    CHECK(jsonl_alert_sink_t::escape("持仓对不上") == "持仓对不上");

    const auto path = temp_path("append");
    std::remove(path.c_str());
    {
        alert_center_t center;
        center.set_throttle(0ms);
        center.add_sink(make_shared<jsonl_alert_sink_t>(path));
        center.raise(severity_t::critical, "ts:a", "position_mismatch", "rb2705 \"long\" 3 vs 2");
        center.raise(severity_t::info, "ts:a", "position_mismatch_cleared", "ok");
    }
    ifstream in(path);
    vector<string> lines;
    for (string line; getline(in, line);)
    {
        lines.push_back(line);
    }
    std::remove(path.c_str());
    REQUIRE(lines.size() == 2u);
    CHECK(lines[0].find("\"severity\":\"critical\"") != string::npos);
    CHECK(lines[0].find("\"source\":\"ts:a\"") != string::npos);
    CHECK(lines[0].find("\"code\":\"position_mismatch\"") != string::npos);
    CHECK(lines[0].find("\"message\":\"rb2705 \\\"long\\\" 3 vs 2\"") != string::npos);
    CHECK(lines[0].find("\"suppressed\":0}") != string::npos);
    CHECK(lines[1].find("\"severity\":\"info\"") != string::npos);

    CHECK_THROWS_AS(jsonl_alert_sink_t("/nonexistent_dir_for_ploutus_test/alerts.jsonl"), const runtime_error&);
}

TEST_CASE("severity names", "[alert]")
{
    CHECK(string(severity_name(severity_t::info)) == "info");
    CHECK(string(severity_name(severity_t::warning)) == "warning");
    CHECK(string(severity_name(severity_t::critical)) == "critical");
}
