/*
 * actor_t：单工作线程执行任务和定时任务。
 */

#include <ploutus/runtime/actor_t.h>

#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <catch.hpp>

using namespace std;
using namespace std::chrono_literals;
using ploutus::runtime::actor_t;

namespace
{
    // 等条件成立，最多 2 秒
    template <typename F>
    bool eventually(F condition)
    {
        const auto deadline = chrono::steady_clock::now() + 2s;
        while (chrono::steady_clock::now() < deadline)
        {
            if (condition()) return true;
            this_thread::sleep_for(1ms);
        }
        return condition();
    }
} // namespace

TEST_CASE("actor runs posted jobs in order on one worker thread", "[actor]")
{
    actor_t actor("[actor_test]");
    actor.start(nullptr);
    vector<int> order;
    thread::id worker;
    for (int i = 0; i < 100; ++i)
    {
        actor.post([&, i]
        {
            if (i == 0) worker = this_thread::get_id();
            CHECK(this_thread::get_id() == worker);
            order.push_back(i);
        });
    }
    actor.wait_idle();
    REQUIRE(order.size() == 100);
    for (int i = 0; i < 100; ++i)
    {
        CHECK(order[i] == i);
    }

    CHECK(actor.call([&] { return order.size() * 2; }) == 200u);
    CHECK_FALSE(actor.on_worker());
    CHECK(actor.call([&] { return actor.on_worker(); }));
    // 工作线程上不能 wait_idle
    CHECK(actor.call([&]
    {
        try
        {
            actor.wait_idle();
        }
        catch (const logic_error&)
        {
            return true;
        }
        return false;
    }));
}

TEST_CASE("actor timers fire by due time, can be replaced and cancelled", "[actor]")
{
    actor_t actor("[actor_test]");
    actor.start(nullptr);
    mutex lock;
    vector<string> fired;
    const auto record = [&](const string& name) { return [&, name] { lock_guard<mutex> guard(lock); fired.push_back(name); }; };
    const auto now = actor_t::clock_t::now();

    actor.schedule("late", now + 60ms, record("late"));
    actor.schedule("early", now + 20ms, record("early"));
    actor.schedule("dropped", now + 30ms, record("dropped"));
    actor.cancel("dropped");
    actor.schedule("moved", now + 50ms, record("moved-old"));
    actor.schedule("moved", now + 40ms, record("moved-new"));   // 同名覆盖
    CHECK(actor.scheduled("late"));
    CHECK_FALSE(actor.scheduled("dropped"));

    REQUIRE(eventually([&] { lock_guard<mutex> guard(lock); return fired.size() == 3; }));
    this_thread::sleep_for(20ms);
    lock_guard<mutex> guard(lock);
    CHECK((fired == vector<string>{ "early", "moved-new", "late" }));
    CHECK_FALSE(actor.scheduled("late"));
}

TEST_CASE("actor stop drains queued jobs, drops timers and rejects new work", "[actor]")
{
    actor_t actor("[actor_test]");
    actor.start(nullptr);
    atomic<int> ran{ 0 };
    atomic<bool> timer_fired{ false };
    actor.post([] { this_thread::sleep_for(20ms); });
    for (int i = 0; i < 10; ++i)
    {
        actor.post([&] { ++ran; });
    }
    actor.schedule("timer", actor_t::clock_t::now() + 30ms, [&] { timer_fired = true; });
    actor.stop();
    CHECK(ran == 10);
    this_thread::sleep_for(50ms);
    CHECK_FALSE(timer_fired);
    CHECK_FALSE(actor.post([] {}));
    CHECK_THROWS_AS(actor.call([] { return 1; }), const runtime_error&);
}

TEST_CASE("actor keeps its owner alive until the worker thread exits", "[actor]")
{
    auto owner = make_shared<int>(7);
    weak_ptr<int> watch = owner;
    actor_t actor("[actor_test]");
    actor.start(owner);
    owner.reset();
    CHECK_FALSE(watch.expired());
    actor.stop();
    CHECK(eventually([&] { return watch.expired(); }));
}

TEST_CASE("actor keeps per-producer order across threads and jobs posted from the worker", "[actor]")
{
    actor_t actor("[actor_test]");
    actor.start(nullptr);
    constexpr int kProducers = 4;
    constexpr int kJobs = 5000;
    vector<vector<int>> seen(kProducers);   // 只在工作线程上写
    int nested = 0;
    vector<thread> producers;
    for (int p = 0; p < kProducers; ++p)
    {
        producers.emplace_back([&, p]
        {
            for (int i = 0; i < kJobs; ++i)
            {
                actor.post([&, p, i]
                {
                    seen[p].push_back(i);
                    // 工作线程上投递的任务排到后面的批次，不在当前批里插队
                    if (i % 1000 == 0) actor.post([&] { ++nested; });
                });
            }
        });
    }
    for (auto& t : producers)
    {
        t.join();
    }
    actor.wait_idle();
    for (int p = 0; p < kProducers; ++p)
    {
        REQUIRE(seen[p].size() == static_cast<size_t>(kJobs));
        bool ordered = true;
        for (int i = 0; i < kJobs; ++i)
        {
            if (seen[p][i] != i) ordered = false;
        }
        CHECK(ordered);
    }
    CHECK(nested == kProducers * (kJobs / 1000));
    actor.stop();
}

TEST_CASE("actor runs due timers before the queued jobs of the same batch", "[actor]")
{
    actor_t actor("[actor_test]");
    actor.start(nullptr);
    vector<string> fired;   // 只在工作线程上写
    // 先让工作线程忙着，期间定时任务到期、mailbox 里也排上任务
    actor.post([] { this_thread::sleep_for(30ms); });
    actor.schedule("timer", actor_t::clock_t::now() + 5ms, [&] { fired.push_back("timer"); });
    this_thread::sleep_for(10ms);
    actor.post([&] { fired.push_back("job"); });
    actor.wait_idle();
    REQUIRE(eventually([&] { return actor.call([&] { return fired.size(); }) == 2u; }));
    CHECK((actor.call([&] { return fired; }) == vector<string>{ "timer", "job" }));
    actor.stop();
}

TEST_CASE("actor wait_idle returns for several waiters and job exceptions do not stop the worker", "[actor]")
{
    actor_t actor("[actor_test]");
    actor.start(nullptr);
    atomic<int> ran{ 0 };
    actor.post([] { throw runtime_error("boom"); });
    for (int i = 0; i < 1000; ++i)
    {
        actor.post([&] { ++ran; });
    }
    vector<thread> waiters;
    atomic<int> returned{ 0 };
    for (int i = 0; i < 3; ++i)
    {
        waiters.emplace_back([&]
        {
            actor.wait_idle();
            ++returned;
        });
    }
    for (auto& t : waiters)
    {
        t.join();
    }
    CHECK(returned == 3);
    CHECK(ran == 1000);
    // 空闲时再 wait_idle 立即返回
    actor.wait_idle();
    actor.stop();
}
