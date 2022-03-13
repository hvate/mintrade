#include "stdafx.h"
#include "CppUnitTest.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;


#include <thread>
#include <boost/circular_buffer.hpp>
#include <boost/chrono.hpp>
#include <ploutus/utils/container_monitor.h>

using boost::circular_buffer;
using ploutus::utils::container_monitor;

namespace ut
{
	TEST_CLASS(container_monitor_tests)
	{
	public:
        container_monitor_tests() : v_(0), p_(0), container_(1)
        {
        }
		TEST_METHOD(cm_simple_test)
		{
            std::thread t1(&container_monitor_tests::producer, this);
            std::thread t2(&container_monitor_tests::consumer, this);
            t1.join();
            t2.join();
            v_ = 0;
            p_ = 0;
		}
        TEST_METHOD(cm_empty_wait)
        {
            std::thread t(&container_monitor_tests::empty_wait, this, std::ref(container_));
            boost::this_thread::sleep_for(boost::chrono::seconds(2));
            Assert::AreEqual(0, v_);
            container_.push_front(1);
            t.join();
            Assert::AreEqual(1, v_);
            v_ = 0;
        }
        TEST_METHOD(cm_full_wait)
        {
            std::thread t(&container_monitor_tests::full_wait, this, std::ref(container_));
            boost::this_thread::sleep_for(boost::chrono::seconds(2));
            Assert::AreEqual(0, p_);
            v_ = container_.pop_front();
            Assert::AreEqual(1, v_);
            v_ = container_.pop_front();
            Assert::AreEqual(2, v_);
            t.join();
            Assert::AreEqual(2, p_);
            v_ = 0;
            p_ = 0;
        }
    private:
        void producer()
        {
            boost::this_thread::sleep_for(boost::chrono::seconds(2));
            p_ = 1;
            Assert::AreEqual(0, v_);
            container_.push_front(1);
            while (v_ != 1)
            {
                boost::this_thread::sleep_for(boost::chrono::milliseconds(10));
            }
            container_.push_front(2);
            p_ = 2;
            container_.push_front(3);
            p_ = 3;
        }
        void consumer()
        {
            while (p_ != 1)
            {
                boost::this_thread::sleep_for(boost::chrono::milliseconds(10));
            }
            v_ = container_.pop_front();
            Assert::AreEqual(1, v_);
            while (p_ != 2)
            {
                boost::this_thread::sleep_for(boost::chrono::milliseconds(10));
            }
            v_ = container_.pop_front();
            Assert::AreEqual(2, v_);
            while (p_ != 3)
            {
                boost::this_thread::sleep_for(boost::chrono::milliseconds(10));
            }
            v_ = container_.pop_front();
            Assert::AreEqual(3, v_);
        }
        void empty_wait(container_monitor<circular_buffer<int>> & c)
        {
            v_ = c.pop_front();
        }
        void full_wait(container_monitor<circular_buffer<int>> & c)
        {
            c.push_front(1);
            c.push_front(2);
            p_ = 2;
        }
    private:
        int v_;
        int p_;
        container_monitor<circular_buffer<int>> container_;
	};
}