#include "stdafx.h"
#include "CppUnitTest.h"
#include <ploutus/os/timer_i.h>
#include <thread>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace ploutus::os;
using namespace std;

namespace ut
{
    class timer_t : public timer_i
    {
    public:
        virtual void ontime() override final
        {
            done = true;
        }
        bool done = false;
        virtual ~timer_t()
        {
            stop();
        }
    };

    class raw_timer_t : public timer_i
    {
    public:
        virtual void ontime() override final
        {
            *done = true;
        }
        virtual ~raw_timer_t()
        {
            stop();
        }
        bool * done;
    };
	TEST_CLASS(timer_test)
	{
	public:
        TEST_CLASS_INITIALIZE(init)
        {
            timer_i::init();
        }
		TEST_METHOD(start_test)
		{
            timer_t t;
            t.done = false;
            t.start(timer_t::millis_t(1000));
            Assert::AreEqual(false, t.done);
            this_thread::sleep_for(timer_t::millis_t(1001));
            Assert::AreEqual(true, t.done);
		}
		TEST_METHOD(stop_test)
		{
            timer_t t;
            t.done = false;
            t.start(timer_t::millis_t(2000));
            Assert::AreEqual(false, t.done);
            this_thread::sleep_for(timer_t::millis_t(1000));
            Assert::AreEqual(false, t.done);
            t.stop();
            this_thread::sleep_for(timer_t::millis_t(1000));
            Assert::AreEqual(false, t.done);
            this_thread::sleep_for(timer_t::millis_t(1000));
            Assert::AreEqual(false, t.done);
            bool done = false;
            {
                raw_timer_t t;
                t.done = &done;
                t.start(raw_timer_t::millis_t(500));
                this_thread::sleep_for(timer_t::millis_t(250));
            }
            Assert::AreEqual(false, done);
            this_thread::sleep_for(timer_t::millis_t(250));
            Assert::AreEqual(false, done);
		}
        TEST_METHOD(multit_test)
        {
            shared_ptr<timer_t> t0_7(new timer_t);
            timer_t t0_12;
            timer_t t0_5;
            t0_7->start(timer_t::millis_t(7000));
            t0_12.start(timer_t::millis_t(12000));
            t0_5.start(timer_t::millis_t(5000));
            this_thread::sleep_for(timer_t::millis_t(1000));
            Assert::AreEqual(false, t0_7->done);
            Assert::AreEqual(false, t0_12.done);
            Assert::AreEqual(false, t0_5.done);
            timer_t t1_2;
            timer_t t1_8;
            timer_t t1_11;
            timer_t t1_13;
            t1_2.start(timer_t::millis_t(2000));
            t1_8.start(timer_t::millis_t(8000));
            t1_11.start(timer_t::millis_t(11000));
            t1_13.start(timer_t::millis_t(13000));
            this_thread::sleep_for(timer_t::millis_t(2000));
            Assert::AreEqual(false, t0_7->done);
            Assert::AreEqual(false, t0_12.done);
            Assert::AreEqual(false, t0_5.done);
            Assert::AreEqual(true, t1_2.done);
            Assert::AreEqual(false, t1_8.done);
            Assert::AreEqual(false, t1_11.done);
            Assert::AreEqual(false, t1_13.done);
            this_thread::sleep_for(timer_t::millis_t(3999));
            t0_7.reset();
            Assert::AreEqual(false, t0_12.done);
            Assert::AreEqual(true, t0_5.done);
            Assert::AreEqual(true, t1_2.done);
            Assert::AreEqual(false, t1_8.done);
            Assert::AreEqual(false, t1_11.done);
            Assert::AreEqual(false, t1_13.done);
            this_thread::sleep_for(timer_t::millis_t(5001));
            Assert::AreEqual(true, t0_12.done);
            Assert::AreEqual(true, t0_5.done);
            Assert::AreEqual(true, t1_2.done);
            Assert::AreEqual(true, t1_8.done);
            Assert::AreEqual(true, t1_11.done);
            Assert::AreEqual(false, t1_13.done);
            this_thread::sleep_for(timer_t::millis_t(2000));
            Assert::AreEqual(true, t1_13.done);
        }
        TEST_CLASS_CLEANUP(fini)
        {
            timer_i::fini();
        }
	};
}