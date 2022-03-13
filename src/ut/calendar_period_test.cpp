#include "stdafx.h"
#include "CppUnitTest.h"
#include <ploutus/time/calendar_period_t.h>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace ploutus::time;

namespace ut
{
	TEST_CLASS(calendar_period_test)
	{
	public:
		
		TEST_METHOD(cap_test)
		{
            calendar_period_t p1("20091020T09:00:00.123", "20141020T17:54:32.109");
            Assert::IsTrue(p1.beg() == calendar_time_t("20091020T09:00:00.123"));
            Assert::IsTrue(p1.end() == calendar_time_t("20141020T17:54:32.109"));

            clock_periods_t periods = std::vector<clock_period_t> 
            {
                clock_period_t("09:30:00.000", "11:30:00.000"),
                clock_period_t("13:00:00.000", "15:00:00.000"),
                clock_period_t("16:00:00.000", "18:00:00.000")
            };
            calendar_period_t cp1("20070707T10:00:00", "20070707T17:00:00");
            calendar_periods_t cps1 = std::vector<calendar_period_t>
            {
                calendar_period_t("20070707T10:00:00.000", "20070707T11:30:00.000"),
                calendar_period_t("20070707T13:00:00.000", "20070707T15:00:00.000"),
                calendar_period_t("20070707T16:00:00.000", "20070707T17:00:00.000")
            };
            Assert::IsTrue(cp1.intersect(periods) == cps1);

            calendar_period_t cp2("20070707T12:00:00", "20070709T15:30:00");
            calendar_periods_t cps2 = std::vector<calendar_period_t>
            {
                calendar_period_t("20070707T13:00:00.000", "20070707T15:00:00.000"),
                calendar_period_t("20070707T16:00:00.000", "20070707T18:00:00.000"),
                calendar_period_t("20070708T09:30:00.000", "20070708T11:30:00.000"),
                calendar_period_t("20070708T13:00:00.000", "20070708T15:00:00.000"),
                calendar_period_t("20070708T16:00:00.000", "20070708T18:00:00.000"),
                calendar_period_t("20070709T09:30:00.000", "20070709T11:30:00.000"),
                calendar_period_t("20070709T13:00:00.000", "20070709T15:00:00.000"),
            };
            Assert::IsTrue(cp2.intersect(periods) == cps2);

            calendar_period_t cp3("20070707T12:00:00", "20070709T24:00:00");
            calendar_periods_t cps3 = std::vector<calendar_period_t>
            {
                calendar_period_t("20070707T13:00:00.000", "20070707T15:00:00.000"),
                calendar_period_t("20070707T16:00:00.000", "20070707T18:00:00.000"),
                calendar_period_t("20070708T09:30:00.000", "20070708T11:30:00.000"),
                calendar_period_t("20070708T13:00:00.000", "20070708T15:00:00.000"),
                calendar_period_t("20070708T16:00:00.000", "20070708T18:00:00.000"),
                calendar_period_t("20070709T09:30:00.000", "20070709T11:30:00.000"),
                calendar_period_t("20070709T13:00:00.000", "20070709T15:00:00.000"),
                calendar_period_t("20070709T16:00:00.000", "20070709T18:00:00.000"),
            };
            Assert::IsTrue(cp3.intersect(periods) == cps3);

            calendar_periods_t cps4 = std::vector<calendar_period_t>
            {
                calendar_period_t("20070707T13:30:00.000", "20070708T08:00:00.000"),
                calendar_period_t("20070708T19:00:00.000", "20070709T17:50:00.000"),
            };
            calendar_periods_t cpsg4 = std::vector<calendar_period_t>
            {
                calendar_period_t("20070707T13:30:00.000", "20070707T15:00:00.000"),
                calendar_period_t("20070707T16:00:00.000", "20070707T18:00:00.000"),
                calendar_period_t("20070709T09:30:00.000", "20070709T11:30:00.000"),
                calendar_period_t("20070709T13:00:00.000", "20070709T15:00:00.000"),
                calendar_period_t("20070709T16:00:00.000", "20070709T17:50:00.000"),
            };
            Assert::IsTrue(cps4.intersect(periods) == cpsg4);
        }

	};
}