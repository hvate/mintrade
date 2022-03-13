#include "stdafx.h"
#include "CppUnitTest.h"
#include <ploutus/time/clock_period_t.h>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace ploutus::time;

namespace ut
{
    TEST_CLASS(clock_period_test)
    {
    public:

        TEST_METHOD(cp_test)
        {
            {
                clock_period_t p1("10:00:00", "11:00:00");
                clock_period_t p2(clock_time_t(10), clock_time_t(11));
                Assert::IsTrue(p1.relate(p2) == clock_period_t::SAME);
                Assert::IsTrue(p1.does_intersect(p2));
            }
            {
                clock_period_t p1("10:00:00", "11:00:00");
                clock_period_t p2("12:00:00", "13:00:00");
                Assert::IsTrue(p1.relate(p2) == clock_period_t::AHEAD);
                Assert::IsFalse(p1.does_intersect(p2));

            }
            {
                clock_period_t p1("10:00:00", "11:00:00");
                clock_period_t p2("11:00:00", "13:00:00");
                Assert::IsTrue(p1.relate(p2) == clock_period_t::AHEAD);
                Assert::IsFalse(p1.does_intersect(p2));
            }
            {
                clock_period_t p1("10:00:00", "12:00:00");
                clock_period_t p2("11:00:00", "13:00:00");
                Assert::IsTrue(p1.relate(p2) == clock_period_t::INTER_AHEAD);
                Assert::IsTrue(p1.does_intersect(p2));
                Assert::IsTrue(p1.intersect(p2) == clock_period_t("11:00:00", "12:00:00"));
                Assert::IsTrue(p2.intersect(p1) == clock_period_t("11:00:00", "12:00:00"));
            }
            {
                clock_period_t p1("10:00:00", "13:00:00");
                clock_period_t p2("11:00:00", "13:00:00");
                Assert::IsTrue(p1.relate(p2) == clock_period_t::CONTAINING);
                Assert::IsTrue(p1.does_intersect(p2));
                Assert::IsTrue(p1.intersect(p2) == clock_period_t("11:00:00", "13:00:00"));
                Assert::IsTrue(p2.intersect(p1) == clock_period_t("11:00:00", "13:00:00"));
            }
            {
                clock_period_t p1("10:00:00", "14:00:00");
                clock_period_t p2("11:00:00", "13:00:00");
                Assert::IsTrue(p1.relate(p2) == clock_period_t::CONTAINING);
                Assert::IsTrue(p1.does_intersect(p2));
                Assert::IsTrue(p1.intersect(p2) == clock_period_t("11:00:00", "13:00:00"));
                Assert::IsTrue(p2.intersect(p1) == clock_period_t("11:00:00", "13:00:00"));
            }
            {
                clock_period_t p1("11:00:00", "14:00:00");
                clock_period_t p2("11:00:00", "13:00:00");
                Assert::IsTrue(p1.relate(p2) == clock_period_t::CONTAINING);
                Assert::IsTrue(p1.does_intersect(p2));
                Assert::IsTrue(p1.intersect(p2) == clock_period_t("11:00:00", "13:00:00"));
                Assert::IsTrue(p2.intersect(p1) == clock_period_t("11:00:00", "13:00:00"));

            }
            {
                clock_period_t p1("11:00:00", "12:00:00");
                clock_period_t p2("11:00:00", "13:00:00");
                Assert::IsTrue(p1.relate(p2) == clock_period_t::CONTAINED);
                Assert::IsTrue(p1.does_intersect(p2));
                Assert::IsTrue(p1.intersect(p2) == clock_period_t("11:00:00", "12:00:00"));
                Assert::IsTrue(p2.intersect(p1) == clock_period_t("11:00:00", "12:00:00"));

            }
            {
                clock_period_t p1("12:00:00", "13:00:00");
                clock_period_t p2("11:00:00", "13:00:00");
                Assert::IsTrue(p1.relate(p2) == clock_period_t::CONTAINED);
                Assert::IsTrue(p1.does_intersect(p2));
                Assert::IsTrue(p1.intersect(p2) == clock_period_t("12:00:00", "13:00:00"));
                Assert::IsTrue(p2.intersect(p1) == clock_period_t("12:00:00", "13:00:00"));

            }
            {
                clock_period_t p1("11:30:00", "12:30:00");
                clock_period_t p2("11:00:00", "13:00:00");
                Assert::IsTrue(p1.relate(p2) == clock_period_t::CONTAINED);
                Assert::IsTrue(p1.does_intersect(p2));
                Assert::IsTrue(p1.intersect(p2) == clock_period_t("11:30:00", "12:30:00"));
                Assert::IsTrue(p2.intersect(p1) == clock_period_t("11:30:00", "12:30:00"));

            }
            {
                clock_period_t p1("11:30:00", "15:30:00");
                clock_period_t p2("11:00:00", "13:00:00");
                Assert::IsTrue(p1.relate(p2) == clock_period_t::INTER_AFTER);
                Assert::IsTrue(p1.does_intersect(p2));
                Assert::IsTrue(p1.intersect(p2) == clock_period_t("11:30:00", "13:00:00"));
                Assert::IsTrue(p2.intersect(p1) == clock_period_t("11:30:00", "13:00:00"));
            }
            {
                clock_period_t p1("13:00:00", "15:30:00");
                clock_period_t p2("11:00:00", "13:00:00");
                Assert::IsTrue(p1.relate(p2) == clock_period_t::AFTER);
                Assert::IsFalse(p1.does_intersect(p2));
            }
            {
                clock_period_t p1("14:10:00", "15:30:00");
                clock_period_t p2("11:00:00", "13:00:00");
                Assert::IsTrue(p1.relate(p2) == clock_period_t::AFTER);
                Assert::IsFalse(p1.does_intersect(p2));
                using std::string;
                Assert::AreEqual(string(p1.beg()), string("14:10:00.000"));
                Assert::AreEqual(string(p2.end()), string("13:00:00.000"));
            }
        }
        TEST_METHOD(cps_test)
        {
            using ploutus::time::clock_periods_t;
            clock_periods_t periods = std::vector<clock_period_t>
            {
                clock_period_t{ "09:30:00.000", "11:30:00.000" },
                clock_period_t{ "13:00:00.000", "15:00:00.000" }
            };
            clock_period_t p1{ "08:00:00", "17:00:00" };
            Assert::IsTrue(p1.intersect(periods) == periods);
            Assert::IsTrue(periods.intersect(p1) == periods);
            clock_period_t p2{ "09:30:00", "15:00:00" };
            Assert::IsTrue(periods.intersect(p2) == periods);
            clock_period_t p3{ "11:30:00", "13:00:00" };
            Assert::IsTrue(p3.intersect(periods) == clock_periods_t());
            clock_period_t p4{ "11:50:00", "12:30:00" };
            Assert::IsTrue(p4.intersect(periods) == clock_periods_t());

            clock_period_t p5{ "10:50:00", "13:30:00" };
            clock_periods_t p5g = std::vector<clock_period_t>
            {
                clock_period_t{ "10:50:00.000", "11:30:00.000" },
                clock_period_t{ "13:00:00.000", "13:30:00.000" }
            };
            Assert::IsTrue(periods.intersect(p5) == p5g);

            clock_period_t p6{ "09:30:00", "13:30:00" };
            clock_periods_t p6g = std::vector<clock_period_t>
            {
                clock_period_t{ "09:30:00.000", "11:30:00.000" },
                clock_period_t{ "13:00:00.000", "13:30:00.000" }
            };
            Assert::IsTrue(periods.intersect(p6) == p6g);

            clock_period_t p7{ "11:30:00", "13:30:00" };
            clock_periods_t p7g = std::vector<clock_period_t>
            {
                clock_period_t{ "13:00:00.000", "13:30:00.000" }
            };
            Assert::IsTrue(periods.intersect(p7) == p7g);

            clock_period_t p8{ "10:50:00", "15:00:00" };
            clock_periods_t p8g = std::vector<clock_period_t>
            {
                clock_period_t{ "10:50:00.000", "11:30:00.000" },
                clock_period_t{ "13:00:00.000", "15:00:00.000" }
            };
            Assert::IsTrue(periods.intersect(p8) == p8g);

            clock_period_t p9{ "10:50:00", "13:00:00" };
            clock_periods_t p9g = std::vector<clock_period_t>
            {
                clock_period_t{ "10:50:00.000", "11:30:00.000" }
            };
            Assert::IsTrue(periods.intersect(p9) == p9g);

            clock_periods_t periods3 = std::vector<clock_period_t>
            {
                clock_period_t{ "09:30:00.000", "11:30:00.000" },
                clock_period_t{ "13:00:00.000", "15:00:00.000" },
                clock_period_t{ "16:00:00.000", "18:00:00.000" }
            };
            clock_period_t p10{ "10:37:29.147", "17:54:33.915" };
            clock_periods_t p10g = std::vector<clock_period_t>
            {
                clock_period_t{ "10:37:29.147", "11:30:00.000" },
                clock_period_t{ "13:00:00.000", "15:00:00.000" },
                clock_period_t{ "16:00:00.000", "17:54:33.915" }
            };
            Assert::IsTrue(periods3.intersect(p10) == p10g);
            Assert::IsTrue(p10.intersect(periods3) == p10g);
        }
    };
}