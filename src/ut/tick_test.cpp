#include "stdafx.h"
#include "CppUnitTest.h"
#include <ploutus/pricer/tick_t.h>
#include <ploutus/i/serializer_i.h>
#include <sstream>
#include <memory>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace ploutus::pricer;
using namespace ploutus::i;
using namespace ploutus::time;
using namespace std;

namespace ut
{
	TEST_CLASS(tick_test)
	{
	public:
        class str_serializer_t: public serializer_i, public deserializer_i
        {
        private:
            virtual void do_emit(const double & d) final
            {
                ss_ << " " << d;
            }
            virtual void do_emit(const uint64_t & d) final
            {
                ss_ << " " << d;
            }
            virtual void do_emit(const int64_t & d) final
            {
                ss_ << " " << d;
            }

            virtual void do_emit(const string & t) final
            {
                ss_ << " " << t;
            }
            virtual void do_absorb(uint64_t & d) final
            {
                ss_ >> d;
            }
            virtual void do_absorb(int64_t & d) final
            {
                ss_ >> d;
            }

            virtual void do_absorb(double & d) final
            {
                ss_ >> d;
            }
            virtual void do_absorb(string & t) final
            {
                ss_ >> t;
            }
        public:
            string get(void) const
            {
                return ss_.str();
            }
            void set(const string & str)
            {
                ss_.str(str);
            }
        private:
            stringstream ss_;
        };
		TEST_METHOD(test_tick)
		{
            tick_t t1(
                calendar_time_t("20140628T15:20:00"),
                1, 2, 3, 4, 5, 6);
            auto ss = shared_ptr<str_serializer_t>(new str_serializer_t);
            t1.serialize(ss);
            Assert::AreEqual(ss->get(), string(" 20140628 15:20:00.000 1 2 3 4 5 6"));
            tick_t t2;
            t2.deserialize(ss);

            str_serializer_t ss2;
            t2.serialize(ss2);
            Assert::AreEqual(ss2.get(), string(" 20140628 15:20:00.000 1 2 3 4 5 6"));
            t2.deserialize(ss2);
            ss.reset(new str_serializer_t);
            t2.serialize(ss);
            Assert::AreEqual(ss->get(), string(" 20140628 15:20:00.000 1 2 3 4 5 6"));
        }
		TEST_METHOD(test_oitick)
		{
            oitick_t t1(
                calendar_time_t("20140628T15:20:00"),
                1, 2, 3, 4, 5, 6, 7);
            auto ss = shared_ptr<str_serializer_t>(new str_serializer_t);
            t1.serialize(ss);
            Assert::AreEqual(ss->get(), string(" 20140628 15:20:00.000 1 2 3 4 5 6 7"));
            oitick_t t2;
            t2.deserialize(ss);

            str_serializer_t ss2;
            t2.serialize(ss2);
            Assert::AreEqual(ss2.get(), string(" 20140628 15:20:00.000 1 2 3 4 5 6 7"));
            t2.deserialize(ss2);
            ss.reset(new str_serializer_t);
            t2.serialize(ss);
            Assert::AreEqual(ss->get(), string(" 20140628 15:20:00.000 1 2 3 4 5 6 7"));
        }
        TEST_METHOD(tick_equal_test)
        {
            tick_t t1(
                calendar_time_t("20140628T15:20:00"),
                1, 2, 3, 4, 5, 6);
            tick_t t2(
                calendar_time_t("20140628T15:20:00"),
                1, 2, 3, 4, 5, 6);
            Assert::IsTrue(t1 == t2);
            tick_t t3(
                calendar_time_t("20140629T15:20:00"),
                1, 2, 3, 4, 5, 6);
            tick_t t4(
                calendar_time_t("20140628T17:20:00"),
                1, 2, 3, 4, 5, 6);
            tick_t t5(
                calendar_time_t("20140628T15:20:00"),
                2, 2, 3, 4, 5, 6);
            tick_t t6(
                calendar_time_t("20140628T15:20:00"),
                1, 3, 3, 4, 5, 6);
            tick_t t7(
                calendar_time_t("20140628T15:20:00"),
                1, 2, 4, 4, 5, 6);
            tick_t t8(
                calendar_time_t("20140628T15:20:00"),
                1, 2, 3, 5, 5, 6);
            tick_t t9(
                calendar_time_t("20140628T15:20:00"),
                1, 2, 3, 4, 6, 6);
            tick_t t10(
                calendar_time_t("20140628T15:20:00"),
                1, 2, 3, 4, 5, 7);
            Assert::IsFalse(t1 == t3);
            Assert::IsFalse(t1 == t4);
            Assert::IsFalse(t1 == t5);
            Assert::IsFalse(t1 == t6);
            Assert::IsFalse(t1 == t7);
            Assert::IsFalse(t1 == t8);
            Assert::IsFalse(t1 == t9);
            Assert::IsFalse(t1 == t10);
        }

	};
}