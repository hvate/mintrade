#include "stdafx.h"
#include "CppUnitTest.h"
#include <ploutus/time/calendar_time_t.h>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace ut
{
	TEST_CLASS(calendar_time_test)
	{
	public:
		
		TEST_METHOD(cat_test)
		{
            using ploutus::time::calendar_time_t;
            using boost::posix_time::ptime;
            using boost::gregorian::date;
            using boost::posix_time::time_duration;
            using std::string;
            calendar_time_t t1(2012, 11, 17, 10, 11, 59, 777);
            Assert::AreEqual(string(t1), string("20121117T10:11:59.777"));
            calendar_time_t t2("20121117T10:11:59:777");
            Assert::AreEqual(string(t2), string("20121117T10:11:59.777"));
            Assert::IsTrue(t1 == t2);
            calendar_time_t t3(1400, 1, 1, 0, 0, 0, 0);
            Assert::AreEqual(string(t3), string("14000101T00:00:00.000"));
            Assert::IsTrue(t3 < t1);
            calendar_time_t t4(9999, 12, 31, 23, 59, 59, 999);
            Assert::IsTrue(t4 > t1);
            Assert::IsTrue(t3 != t4);
            Assert::AreEqual(string(t4), string("99991231T23:59:59.999"));
            calendar_time_t t5("14000101T00:00:00.000");
            Assert::IsTrue(t5 <= t1);
            Assert::AreEqual(string(t5), string("14000101T00:00:00.000"));
            calendar_time_t t6("99991231T23:59:59.999");
            Assert::AreEqual(string(t6), string("99991231T23:59:59.999"));
            Assert::IsTrue(t6 >= t1);
            calendar_time_t t7("20080228T23:59:60.999");
            Assert::AreEqual(string(t7), string("20080229T00:00:00.999"));
            calendar_time_t t8(2008, 02, 28, 23, 59, 60, 999);
            Assert::AreEqual(string(t8), string("20080229T00:00:00.999"));
            Assert::IsTrue(t7 >= t8);
            Assert::IsTrue(t7 <= t8);

            ptime t(date(2014, 6, 22), time_duration(10, 11, 11, 777000));
            calendar_time_t t9(t);
            Assert::AreEqual(string(t9), string("20140622T10:11:11.777"));
            calendar_time_t t10("20140622T10:11:11.777");
            Assert::IsTrue(ptime(t10) == t);
            Assert::IsTrue(t10.date() == date(2014, 6, 22));

            using ploutus::time::clock_time_t;
            calendar_time_t t11(date(1999, 7, 1), clock_time_t("08:34:59.357"));
            Assert::AreEqual(string(t11), string("19990701T08:34:59.357"));
		}
	};
}