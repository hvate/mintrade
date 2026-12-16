/*
 * Unit tests for ploutus::utils::lf_thread_pool.
 */

#include <ploutus/utils/dist_thread_pool.h>
#include <ploutus/utils/lf_thread_pool.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <future>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <catch.hpp>

using ploutus::utils::dist_thread_pool;
using ploutus::utils::lf_thread_pool;

namespace
{
    class lf_thread_pool_fake : public lf_thread_pool<int>
    {
        public:
            lf_thread_pool_fake()
            {
                start_all(2);
            }

            virtual void handle_task(int t) final
            {
                REQUIRE(i_ == t);
            }

            void set(int i)
            {
                i_ = i;
            }

            ~lf_thread_pool_fake()
            {
                kill_all();
            }

        private:
            std::atomic<int> i_{0};
    };

    class lf_thread_pool_sum : public lf_thread_pool<int>
    {
        public:
            lf_thread_pool_sum()
            {
                start_all(2);
            }

            virtual void handle_task(int i) final
            {
                std::this_thread::sleep_for(std::chrono::seconds(1));
                sum_ += i;
            }

            std::atomic_int sum_;

            ~lf_thread_pool_sum()
            {
                kill_all();
            }
    };


    // 单线程池：任务 0 卡住 worker，期间入队的任务应按入队顺序执行。
    class lf_thread_pool_order : public lf_thread_pool<int>
    {
        public:
            lf_thread_pool_order()
              : gate_(release_.get_future().share())
            {
                start_all(1);
            }

            ~lf_thread_pool_order()
            {
                kill_all();
            }

            virtual void handle_task(int t) final
            {
                if (t == 0) gate_.wait();

                std::lock_guard<std::mutex> lock(mutex_);
                seen_.push_back(t);
            }

            void release()
            {
                release_.set_value();
            }

            std::vector<int> seen()
            {
                std::lock_guard<std::mutex> lock(mutex_);
                return seen_;
            }

        private:
            std::promise<void> release_;
            std::shared_future<void> gate_;
            std::mutex mutex_;
            std::vector<int> seen_;
    };

    // 按 key 记录收到的序号；偶尔停一下，放大 worker 之间的调度差异。
    class dist_thread_pool_order : public dist_thread_pool<std::pair<int, int>>
    {
        public:
            dist_thread_pool_order()
            {
                start_all(4);
            }

            ~dist_thread_pool_order()
            {
                kill_all();
            }

            virtual void handle_task(std::pair<int, int> task) final
            {
                if (task.second % 5 == 0) std::this_thread::sleep_for(std::chrono::microseconds(50));

                std::lock_guard<std::mutex> lock(mutex_);
                seen_[task.first].push_back(task.second);
                ++count_;
            }

            size_t count()
            {
                std::lock_guard<std::mutex> lock(mutex_);
                return count_;
            }

            std::vector<int> seen(int key)
            {
                std::lock_guard<std::mutex> lock(mutex_);
                return seen_[key];
            }

        private:
            std::mutex mutex_;
            std::map<int, std::vector<int>> seen_;
            size_t count_ = 0;
    };

} // namespace

TEST_CASE("lf_simple", "[lf]")
{
    lf_thread_pool_fake lf;
    for (int i = 0; i < 5; ++i)
    {
        lf.set(i);
        lf.notify_task(i);
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }
}

TEST_CASE("lf_full_parallel", "[lf]")
{
    lf_thread_pool_sum lf;
    lf.spawn();
    lf.spawn();
    lf.sum_ = 0;
    auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < 4; ++i)
    {
        lf.notify_task(i);
    }
    while (lf.sum_ != 6)
    {
        std::this_thread::yield();
    }
    auto end = std::chrono::steady_clock::now();
    REQUIRE((end - start) < (std::chrono::milliseconds(2000)));
    REQUIRE((end - start) > (std::chrono::milliseconds(1000)));
}

TEST_CASE("lf_kill_empty", "[lf]")
{
    lf_thread_pool_sum lf;
    lf.kill();
    lf.kill_all();
}

TEST_CASE("lf_some_block", "[lf]")
{
    lf_thread_pool_sum lf;
    lf.sum_ = 0;
    auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < 4; ++i)
    {
        lf.notify_task(i);
    }
    while (lf.sum_ != 6)
    {
        std::this_thread::yield();
    }
    auto end = std::chrono::steady_clock::now();
    REQUIRE((end - start) < std::chrono::milliseconds(3000));
    REQUIRE((end - start) > std::chrono::milliseconds(2000));
}

TEST_CASE("lf_thread_pool runs queued tasks in FIFO order", "[lf]")
{
    lf_thread_pool_order lf;
    lf.notify_task(0);
    for (int i = 1; i <= 50; ++i)
    {
        lf.notify_task(i);
    }

    lf.release();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (lf.seen().size() < 51 && std::chrono::steady_clock::now() < deadline)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    std::vector<int> expected;
    for (int i = 0; i <= 50; ++i)
    {
        expected.push_back(i);
    }

    REQUIRE(lf.seen() == expected);
}

TEST_CASE("dist_thread_pool keeps tasks with the same key in order", "[lf]")
{
    dist_thread_pool_order pool;
    const int keys = 8;
    const int per_key = 300;
    for (int i = 1; i <= per_key; ++i)
    {
        for (int key = 0; key < keys; ++key)
        {
            pool.notify_task(dist_thread_pool_order::key_of("contract" + std::to_string(key)), { key, i });
        }
    }

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (pool.count() < static_cast<size_t>(keys * per_key) && std::chrono::steady_clock::now() < deadline)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    std::vector<int> expected;
    for (int i = 1; i <= per_key; ++i)
    {
        expected.push_back(i);
    }

    for (int key = 0; key < keys; ++key)
    {
        INFO("key=" << key);
        REQUIRE(pool.seen(key) == expected);
    }
}

TEST_CASE("resolve_worker_count keeps explicit counts and defaults to the core count", "[lf][thread_pool]")
{
    using ploutus::utils::resolve_worker_count;
    REQUIRE(resolve_worker_count(1) == 1);
    REQUIRE(resolve_worker_count(96) == 96);

    // 0 = 按 CPU 核数；取不到核数时至少 1 个，不能一个线程都不开
    const unsigned cores = std::thread::hardware_concurrency();
    REQUIRE(resolve_worker_count(0) == (cores > 0 ? cores : 1u));
    REQUIRE(resolve_worker_count(0) >= 1);
}

namespace
{
    // 第一个任务停在 handle_task 里，等测试放行；之后的任务按到达顺序记下
    class gated_pool_t : public dist_thread_pool<std::string>
    {
        public:
            ~gated_pool_t()
            {
                release();
                kill_all();
            }

            void handle_task(std::string task) override
            {
                std::unique_lock<std::mutex> lock(mutex_);
                handled_.push_back(task);
                entered_ = true;
                cv_.notify_all();
                cv_.wait(lock, [this] { return released_; });
            }

            void wait_entered()
            {
                std::unique_lock<std::mutex> lock(mutex_);
                cv_.wait(lock, [this] { return entered_; });
            }

            void release()
            {
                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    released_ = true;
                }
                cv_.notify_all();
            }

            std::vector<std::string> handled()
            {
                std::lock_guard<std::mutex> lock(mutex_);
                return handled_;
            }

        private:
            std::mutex mutex_;
            std::condition_variable cv_;
            bool entered_ = false;
            bool released_ = false;
            std::vector<std::string> handled_;
    };
}

TEST_CASE("dist_thread_pool try_notify_task returns false on a full queue and keeps the task", "[lf]")
{
    gated_pool_t pool;
    REQUIRE(pool.spawn() == 0);
    pool.notify_task(0, std::string("first"));
    pool.wait_entered();

    // worker 停在第一个任务里：队列容量 128，排满之后再投就失败，任务原样留着
    std::vector<std::string> expected{ "first" };
    for (int i = 0; i < 128; ++i)
    {
        std::string task = "task" + std::to_string(i);
        REQUIRE(pool.try_notify_task(0, task));
        expected.push_back("task" + std::to_string(i));
    }

    std::string extra = "extra";
    CHECK_FALSE(pool.try_notify_task(0, extra));
    CHECK(extra == "extra");

    // 放行后照常阻塞投递，顺序不变
    pool.release();
    pool.notify_task(0, extra);
    expected.push_back("extra");
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (pool.handled().size() < expected.size() && std::chrono::steady_clock::now() < deadline)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    CHECK(pool.handled() == expected);
}
