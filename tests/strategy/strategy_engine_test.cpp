/*
 * strategy_engine_t：事件按到达顺序在一个线程上处理、回报入队时拷贝、start 前排队、stop 后丢弃、
 * 队列满时生产者等待不丢事件、事件线程往满队列里投时当场处理。
 */

#include <protobuf/order_t.pb.h>
#include <ploutus/protobuf/msg_t.h>
#include <ploutus/pricer/strategy/strategy_engine_t.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#include <catch.hpp>

using namespace std;
using namespace std::chrono_literals;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::order_result_t;
using ploutus::pricer::strategy::strategy_engine_t;
using ploutus::pricer::strategy::strategy_engine_config_t;
using ploutus::pricer::strategy::strategy_event_sink_i;
using ploutus::pricer::strategy::strategy_feed_frame_t;

namespace
{
    // 记下事件顺序："r<local_id>"（回报）、"j<n>"（任务）、"f<type>"（Ss 侧）
    class recording_sink_t final : public strategy_event_sink_i
    {
        public:
            void on_feed_event(const msg_t& msg, const strategy_feed_frame_t&) override { record("f" + to_string(int(msg.type))); }

            void on_report_event(const msg_t& msg) override
            {
                if (msg.type != msg_t::ORD_STS) return;

                const auto& result = *static_cast<const order_result_t*>(msg.buf);
                record("r" + to_string(result.local_id()) + ":" + to_string(result.filled_volume()));
            }

            void on_job_event(const function<void()>& job) override { job(); }

            void record(const string& event)
            {
                lock_guard<mutex> guard(lock_);
                events_.push_back(event);
                if (!thread_seen_)
                {
                    thread_ = this_thread::get_id();
                    thread_seen_ = true;
                }
                else if (thread_ != this_thread::get_id())
                {
                    one_thread_ = false;
                }
            }

            vector<string> events() const
            {
                lock_guard<mutex> guard(lock_);
                return events_;
            }

            bool one_thread() const
            {
                lock_guard<mutex> guard(lock_);
                return one_thread_;
            }

        private:
            mutable mutex lock_;
            vector<string> events_;
            thread::id thread_;
            bool thread_seen_ = false;
            bool one_thread_ = true;
    };

    strategy_engine_config_t threaded_config(size_t capacity = 64)
    {
        strategy_engine_config_t config;
        config.threaded = true;
        config.capacity = capacity;
        return config;
    }

    void send_report(const strategy_engine_t& engine, order_result_t& result)
    {
        engine.report_port()->recv(msg_t{ msg_t::ORD_STS, &result });
    }
} // namespace

TEST_CASE("strategy engine processes reports and jobs in arrival order on its event thread", "[strategy_engine]")
{
    recording_sink_t sink;
    auto engine = strategy_engine_t::create("engine_test", threaded_config(), &sink);

    // start 之前的事件先排队，起线程后按顺序处理
    order_result_t result;
    result.set_local_id(1);
    send_report(*engine, result);
    CHECK(engine->post([&] { sink.record("j1"); }));
    CHECK(sink.events().empty());
    CHECK_FALSE(engine->started());

    engine->start();
    CHECK(engine->started());
    result.set_local_id(2);
    send_report(*engine, result);
    atomic<bool> on_loop{ false };
    engine->post([&]
    {
        on_loop = engine->on_loop();
        sink.record("j2");
    });
    REQUIRE(engine->wait_idle(2s));

    CHECK((sink.events() == vector<string>{ "r1:0", "j1", "r2:0", "j2" }));
    CHECK(sink.one_thread());
    CHECK(on_loop);
    CHECK_FALSE(engine->on_loop());
    CHECK(engine->published() == 4u);
    CHECK(engine->processed() == 4u);
    engine->stop();
}

TEST_CASE("strategy engine copies a report when it is queued", "[strategy_engine]")
{
    recording_sink_t sink;
    auto engine = strategy_engine_t::create("engine_test", threaded_config(), &sink);

    // 事件线程还没起：入队后改原对象，处理时看到的仍是入队时的值
    order_result_t result;
    result.set_local_id(7);
    result.set_filled_volume(1);
    send_report(*engine, result);
    result.set_filled_volume(5);
    send_report(*engine, result);
    result.set_filled_volume(9);

    engine->start();
    REQUIRE(engine->wait_idle(2s));
    CHECK((sink.events() == vector<string>{ "r7:1", "r7:5" }));
    engine->stop();
}

TEST_CASE("strategy engine keeps each producer's order across threads", "[strategy_engine]")
{
    recording_sink_t sink;
    auto engine = strategy_engine_t::create("engine_test", threaded_config(256), &sink);
    engine->start();

    constexpr int kProducers = 3;
    constexpr int kEvents = 2000;
    vector<thread> producers;
    for (int p = 0; p < kProducers; ++p)
    {
        producers.emplace_back([&, p]
        {
            order_result_t result;
            for (int i = 0; i < kEvents; ++i)
            {
                result.set_local_id(static_cast<uint64_t>(p));
                result.set_filled_volume(i);
                send_report(*engine, result);
            }
        });
    }
    for (auto& t : producers)
    {
        t.join();
    }
    REQUIRE(engine->wait_idle(5s));

    const auto events = sink.events();
    REQUIRE(events.size() == static_cast<size_t>(kProducers * kEvents));
    vector<int> next(kProducers, 0);
    bool ordered = true;
    for (const auto& event : events)
    {
        const auto colon = event.find(':');
        const int producer = stoi(event.substr(1, colon - 1));
        const int index = stoi(event.substr(colon + 1));
        if (index != next[producer]) ordered = false;

        next[producer] = index + 1;
    }
    CHECK(ordered);
    CHECK(sink.one_thread());
    engine->stop();
}

TEST_CASE("strategy engine makes producers wait on a full queue without dropping events", "[strategy_engine]")
{
    recording_sink_t sink;
    auto engine = strategy_engine_t::create("engine_test", threaded_config(4), &sink);

    // 线程没起：4 格占满后生产者等着
    atomic<int> sent{ 0 };
    thread producer([&]
    {
        for (int i = 0; i < 10; ++i)
        {
            engine->post([&sink, i] { sink.record("j" + to_string(i)); });
            ++sent;
        }
    });
    const auto deadline = chrono::steady_clock::now() + 2s;
    while (engine->full_waits() == 0 && chrono::steady_clock::now() < deadline)
    {
        this_thread::sleep_for(1ms);
    }
    CHECK(engine->full_waits() >= 1u);
    CHECK(sent.load() == 4);

    engine->start();
    producer.join();
    REQUIRE(engine->wait_idle(2s));
    const auto events = sink.events();
    REQUIRE(events.size() == 10u);
    for (int i = 0; i < 10; ++i)
    {
        CHECK(events[i] == "j" + to_string(i));
    }
    engine->stop();
}

TEST_CASE("strategy engine handles events inline when the event thread fills its own queue", "[strategy_engine]")
{
    recording_sink_t sink;
    auto engine = strategy_engine_t::create("engine_test", threaded_config(2), &sink);
    engine->start();

    // 事件线程里一口气投 5 个：放得下的排队，放不下的当场处理，不死等自己
    engine->post([&]
    {
        for (int i = 0; i < 5; ++i)
        {
            engine->post([&sink, i] { sink.record("j" + to_string(i)); });
        }
    });
    REQUIRE(engine->wait_idle(2s));
    auto events = sink.events();
    sort(events.begin(), events.end());
    CHECK((events == vector<string>{ "j0", "j1", "j2", "j3", "j4" }));
    CHECK(engine->full_waits() == 0u);
    engine->stop();
}

TEST_CASE("strategy engine drops events after stop and validates its config", "[strategy_engine]")
{
    recording_sink_t sink;
    auto engine = strategy_engine_t::create("engine_test", threaded_config(), &sink);
    auto poster = engine->poster();
    auto port = engine->report_port();
    engine->start();
    engine->stop();
    CHECK(engine->stopped());
    CHECK_FALSE(engine->post([&] { sink.record("late"); }));
    CHECK_FALSE(poster([&] { sink.record("late"); }));
    order_result_t result;
    result.set_local_id(1);
    port->recv(msg_t{ msg_t::ORD_STS, &result });
    REQUIRE_NOTHROW(engine->stop());   // 幂等

    // 引擎析构后接收口和投递函数还被别人拿着：只丢弃
    engine.reset();
    port->recv(msg_t{ msg_t::ORD_STS, &result });
    CHECK_FALSE(poster([&] { sink.record("late"); }));
    CHECK(sink.events().empty());

    CHECK_THROWS_AS(strategy_engine_t::create("engine_test", threaded_config(3), &sink), const invalid_argument&);
    CHECK_THROWS_AS(strategy_engine_t::create("engine_test", threaded_config(), nullptr), const invalid_argument&);
    CHECK(strategy_engine_config_t::wait_from_string("") == strategy_engine_config_t::wait_t::blocking);
    CHECK(strategy_engine_config_t::wait_from_string("busy_spin") == strategy_engine_config_t::wait_t::busy_spin);
    CHECK(string(strategy_engine_config_t::wait_name(strategy_engine_config_t::wait_t::phased)) == "phased");
    CHECK_THROWS_AS(strategy_engine_config_t::wait_from_string("spin"), const invalid_argument&);
}
