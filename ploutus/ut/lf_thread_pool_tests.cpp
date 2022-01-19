#include "stdafx.h"
#include "CppUnitTest.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

#include <ploutus/utils/lf_thread_pool.h>
#include <atomic>
#include <chrono>

using ploutus::utils::lf_thread_pool;
namespace ut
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
            Assert::AreEqual(i_, t);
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
	TEST_CLASS(lf_thread_pool_tests)
	{
	public:
		
		TEST_METHOD(lf_simple)
		{
            lf_thread_pool_fake lf;
            for (int i = 0; i < 20; ++i)
            {
                lf.set(i);
                lf.notify_task(i);
                boost::this_thread::sleep_for(boost::chrono::milliseconds(i * 10 + 1));
            }
		}

        TEST_METHOD(lf_full_parallel)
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
            Assert::IsTrue((end - start) < (std::chrono::milliseconds(2000)));
            Assert::IsTrue((end - start) > (std::chrono::milliseconds(1000)));
        }

        TEST_METHOD(lf_some_block)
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
            Assert::IsTrue((end - start) < std::chrono::milliseconds(3000));
            Assert::IsTrue((end - start) > std::chrono::milliseconds(2000));
        }
	};
}