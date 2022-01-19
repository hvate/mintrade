#include "stdafx.h"
#include "CppUnitTest.h"

#include <ploutus/time/clock_time_t.h>
using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using boost::posix_time::time_duration;
using ploutus::time::clock_time_t;
using std::string;
namespace ut
{
	TEST_CLASS(clock_time_test)
	{
	public:
		
        TEST_METHOD(ct_test)
		{
            clock_time_t t1(10, 11, 59, 777);
            Assert::AreEqual(string(t1), string("10:11:59.777"));
            clock_time_t t2("10:11:59:777");
            Assert::AreEqual(string(t2), string("10:11:59.777"));
            Assert::IsTrue(t1 == t2);
            clock_time_t t3(0, 0, 0, 0);
            Assert::AreEqual(string(t3), string("00:00:00.000"));
            Assert::IsTrue(t3 < t1);
            clock_time_t t4(23, 59, 59, 999);
            Assert::IsTrue(t4 > t1);
            Assert::IsTrue(t3 != t4);
            Assert::AreEqual(string(t4), string("23:59:59.999"));
            clock_time_t t5("00:00:00.000");
            Assert::IsTrue(t5 <= t1);
            Assert::AreEqual(string(t5), string("00:00:00.000"));
            clock_time_t t6("23:59:59.999");
            Assert::AreEqual(string(t6), string("23:59:59.999"));
            Assert::IsTrue(t6 >= t1);
            clock_time_t t7("23:59:60.999");
            Assert::AreEqual(string(t7), string("24:00:00.999"));
            clock_time_t t8(23, 59, 60, 999);
            Assert::AreEqual(string(t8), string("24:00:00.999"));
            Assert::IsTrue(t7 >= t8);
            Assert::IsTrue(t7 <= t8);

            time_duration td(10, 11, 11, 777000);
            clock_time_t t9(td);
            Assert::AreEqual(string(t9), string("10:11:11.777"));
            clock_time_t t10("10:11:11.777");
            Assert::IsTrue(time_duration(t10) == td);

            using namespace ploutus::time;
            Assert::IsTrue(
                (clock_time_t("11:07:35.888") - clock_time_t("10:05:09.222"))
                == (hours_t(1) + minutes_t(2) + seconds_t(26) + millis_t(666)));

            Assert::IsTrue(
                (clock_time_t("11:07:35.888") - minutes_t(2))
                == (clock_time_t("11:05:35.888")));

            Assert::IsTrue(
                (clock_time_t("11:07:35.888") + seconds_t(2))
                == (clock_time_t("11:07:37.888")));
            Assert::IsTrue(
                (clock_time_t("11:07:35.888") += hours_t(2))
                == (clock_time_t("13:07:35.888")));
        }

	};
}