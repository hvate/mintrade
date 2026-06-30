/*
 * Unit tests for ploutus::utils::lf_thread_pool.
 */

#include <ploutus/utils/lf_thread_pool.h>

#include <atomic>
#include <chrono>
#include <thread>

#include <catch.hpp>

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
            int i_;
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
