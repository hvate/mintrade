/*
 * 2026 Hvate
 * All rights reserved.
 *
 * spsc_dispatch_pool_test — 按 key 有序、睡着的分发线程一定被叫醒、队列满时等空位不丢、停止。
 */
#include <ploutus/utils/spsc_dispatch_pool.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <thread>
#include <vector>

#include <catch.hpp>

using ploutus::utils::spsc_dispatch_pool;

namespace
{
    struct task_t
    {
        uint32_t key;
        uint32_t seq;
    };

    template <typename pred_t>
    bool wait_until(pred_t done, std::chrono::milliseconds timeout = std::chrono::milliseconds(5000))
    {
        const auto deadline = std::chrono::steady_clock::now() + timeout;
        while (!done())
        {
            if (std::chrono::steady_clock::now() > deadline) return false;

            std::this_thread::yield();
        }
        return true;
    }

    // 记下每个 key 收到的序号；同一 key 只在一个分发线程上处理，各写各的格子
    class recorder_t : public spsc_dispatch_pool<task_t, 1024>
    {
        public:
            explicit recorder_t(size_t keys)
              : seqs_(keys)
            {
            }

            ~recorder_t()
            {
                stop();
            }

            void handle_task(task_t& task) override
            {
                seqs_[task.key].push_back(task.seq);
                handled_.fetch_add(1, std::memory_order_release);
            }

            uint64_t handled() const
            {
                return handled_.load(std::memory_order_acquire);
            }

            const std::vector<uint32_t>& seqs(size_t key) const
            {
                return seqs_[key];
            }

        private:
            std::vector<std::vector<uint32_t>> seqs_;
            std::atomic<uint64_t> handled_{ 0 };
    };

    // 第一个任务停在 handle_task 里，直到 release；用来把容量 4 的队列排满
    class gated_t : public spsc_dispatch_pool<task_t, 4>
    {
        public:
            ~gated_t()
            {
                release();
                stop();
            }

            void handle_task(task_t& task) override
            {
                std::unique_lock<std::mutex> lock(mutex_);
                entered_ = true;
                cv_.notify_all();
                cv_.wait(lock, [this] { return released_; });
                seqs_.push_back(task.seq);
            }

            bool wait_entered()
            {
                std::unique_lock<std::mutex> lock(mutex_);
                return cv_.wait_for(lock, std::chrono::seconds(5), [this] { return entered_; });
            }

            void release()
            {
                std::lock_guard<std::mutex> lock(mutex_);
                released_ = true;
                cv_.notify_all();
            }

            std::vector<uint32_t> seqs()
            {
                std::lock_guard<std::mutex> lock(mutex_);
                return seqs_;
            }

        private:
            std::mutex mutex_;
            std::condition_variable cv_;
            bool entered_ = false;
            bool released_ = false;
            std::vector<uint32_t> seqs_;
    };
}

TEST_CASE("spsc_dispatch_pool keeps the order of each key in every wait mode", "[spsc]")
{
    for (const int64_t spin_us : { int64_t(0), int64_t(50), int64_t(-1) })
    {
        CAPTURE(spin_us);
        const size_t keys = 7;
        const uint32_t per_key = 3000;
        recorder_t pool(keys);
        REQUIRE(pool.start(3, nullptr, spin_us) == 0);
        CHECK(pool.size() == 3);

        for (uint32_t seq = 0; seq < per_key; ++seq)
        {
            for (uint32_t key = 0; key < keys; ++key)
            {
                pool.post(key, task_t{ key, seq });
            }
        }

        REQUIRE(wait_until([&] { return pool.handled() == keys * per_key; }));
        pool.stop();
        for (size_t key = 0; key < keys; ++key)
        {
            const auto& seqs = pool.seqs(key);
            REQUIRE(seqs.size() == per_key);
            for (uint32_t i = 0; i < per_key; ++i)
            {
                if (seqs[i] != i) FAIL("key " << key << " got seq " << seqs[i] << " at " << i);
            }
        }
    }
}

TEST_CASE("spsc_dispatch_pool always wakes a sleeping worker", "[spsc]")
{
    // 每投一条都等它处理完：分发线程每次都是刚睡下或正要睡，漏叫醒一次这里就超时
    recorder_t pool(1);
    REQUIRE(pool.start(1, nullptr, 0) == 0);
    const uint32_t rounds = 20000;
    for (uint32_t i = 0; i < rounds; ++i)
    {
        pool.post(0, task_t{ 0, i });
        if (!wait_until([&] { return pool.handled() == i + 1; })) FAIL("task " << i << " was not handled: the worker was not woken");
    }
}

TEST_CASE("spsc_dispatch_pool try_post fails on a full queue and post waits for room without losing tasks", "[spsc]")
{
    gated_t pool;
    REQUIRE(pool.start(1, nullptr, 0) == 0);

    // 第一条停在 handle_task 里，再排 4 条排满队列
    pool.post(0, task_t{ 0, 0 });
    REQUIRE(pool.wait_entered());
    for (uint32_t i = 1; i <= 4; ++i)
    {
        REQUIRE(pool.try_post(0, task_t{ 0, i }));
    }
    CHECK_FALSE(pool.try_post(0, task_t{ 0, 99 }));

    std::atomic<bool> posted{ false };
    std::thread producer([&] {
        pool.post(0, task_t{ 0, 5 });
        posted = true;
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    CHECK_FALSE(posted.load());

    pool.release();
    producer.join();
    REQUIRE(wait_until([&] { return pool.seqs().size() == 6; }));
    CHECK(pool.seqs() == (std::vector<uint32_t>{ 0, 1, 2, 3, 4, 5 }));
}

TEST_CASE("spsc_dispatch_pool stop returns while workers sleep or spin, and drops later posts", "[spsc]")
{
    for (const int64_t spin_us : { int64_t(0), int64_t(1000), int64_t(-1) })
    {
        CAPTURE(spin_us);
        recorder_t pool(1);
        REQUIRE(pool.start(2, nullptr, spin_us) == 0);
        pool.post(0, task_t{ 0, 0 });
        REQUIRE(wait_until([&] { return pool.handled() == 1; }));

        pool.stop();
        pool.stop();
        CHECK(pool.size() == 0);
        CHECK(pool.try_post(0, task_t{ 0, 1 }));
        CHECK(pool.handled() == 1);
    }
}

TEST_CASE("spsc_dispatch_pool pins workers to the given cores", "[spsc]")
{
    cpu_set_t cpus;
    CPU_ZERO(&cpus);
    REQUIRE(pthread_getaffinity_np(pthread_self(), sizeof(cpus), &cpus) == 0);

    recorder_t pool(1);
    CHECK(pool.start(1, &cpus, 0) == 0);
    pool.post(0, task_t{ 0, 0 });
    REQUIRE(wait_until([&] { return pool.handled() == 1; }));
}
