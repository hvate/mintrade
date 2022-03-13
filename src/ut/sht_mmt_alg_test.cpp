#include "stdafx.h"
#include "CppUnitTest.h"
#include <ploutus/pricer/short_momentum/algorithm_t.h>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace ploutus::pricer::short_momentum;
using namespace ploutus::pricer;
using namespace ploutus::time;
using namespace std;

namespace ut
{
	TEST_CLASS(sht_mmt_alg_test)
	{
	public:
		
        static inline vector<bar_t> _init_bars(bool cond1_switch = true)
        {
            vector<bar_t> bars
            {
                bar_t(calendar_time_t(), 10),
                bar_t(calendar_time_t(), 10),
                bar_t(calendar_time_t(), 10),
                bar_t(calendar_time_t(), 10),
                bar_t(calendar_time_t(), 10),
                bar_t(calendar_time_t(), 10),
                bar_t(calendar_time_t(), 10),
                bar_t(calendar_time_t(), 10, 10),
                bar_t(calendar_time_t(), 10, cond1_switch ? 20 : 0),
            };
            double v = 10;
            for (auto & bar: bars)
            {
                v += 1;
                bar.update(v, 0);
            }
            v = 0;
            for (auto & bar: bars)
            {
                v += 1;
                bar.update(v, 0);
            }
            return bars;
        }
		TEST_METHOD(sma_long_test)
		{
            {
                bar_t bar(calendar_time_t(), 20, 30);
                algorithm_t alg(0.007, 0.1, 4, 10, _init_bars());
                auto pos = alg.trigger(bar);
                Assert::AreEqual(1, pos);
                alg.update(pos, 20);
                pos = alg.trigger(19.87);
                Assert::AreEqual(1, pos);
                pos = alg.trigger(19.85);
                Assert::AreEqual(0, pos);
                pos = alg.trigger(21.99);
                Assert::AreEqual(1, pos);
                pos = alg.trigger(22.01);
                Assert::AreEqual(0, pos);
                for (int i = 0; i < 3; ++i)
                {
                    pos = alg.trigger(bar_t(calendar_time_t(), 15));
                    Assert::AreEqual(1, pos);
                }
                {
                    bar_t bar(calendar_time_t(), 15, 30);
                    bar.update(13, 0);
                    pos = alg.trigger(bar);
                    Assert::AreEqual(0, pos);
                }
            }
            {
                auto bars = _init_bars();
                bar_t bar(calendar_time_t(), 20, 30);
                algorithm_t alg(0.007, 0.1, 4, 10, _init_bars());
                for (auto & b : bars)
                {
                    auto pos = alg.trigger(b);
                    Assert::AreEqual(0, pos);
                }
                auto pos = alg.trigger(bar);
                Assert::AreEqual(1, pos);
            }
            {
                bar_t bar(calendar_time_t(), 1, 30);
                bar.update(9, 0);
                algorithm_t alg(0.007, 0.1, 4, 10, _init_bars());
                auto pos = alg.trigger(bar);
                Assert::AreEqual(1, pos);
            }
            {
                bar_t bar(calendar_time_t(), 11, 30);
                bar.update(19, 0);
                algorithm_t alg(0.007, 0.1, 4, 10, _init_bars());
                auto pos = alg.trigger(bar);
                Assert::AreEqual(1, pos);
            }
            {
                bar_t bar(calendar_time_t(), 11, 31);
                bar.update(19, 0);
                algorithm_t alg(0.007, 0.1, 4, 10, _init_bars(false));
                auto pos = alg.trigger(bar);
                Assert::AreEqual(1, pos);
            }
		}
		TEST_METHOD(sma_short_test)
		{
            {
                bar_t bar(calendar_time_t(), 1, 30);
                algorithm_t alg(0.007, 0.1, 4, 10, _init_bars());
                auto pos = alg.trigger(bar);
                Assert::AreEqual(-1, pos);
                alg.update(pos, 20);
                pos = alg.trigger(20.13);
                Assert::AreEqual(-1, pos);
                pos = alg.trigger(20.15);
                Assert::AreEqual(0, pos);
                pos = alg.trigger(18.01);
                Assert::AreEqual(-1, pos);
                pos = alg.trigger(17.99);
                Assert::AreEqual(0, pos);
                for (int i = 0; i < 3; ++i)
                {
                    pos = alg.trigger(bar_t(calendar_time_t(), 18));
                    Assert::AreEqual(-1, pos);
                }
                {
                    bar_t bar(calendar_time_t(), 18.5, 0);
                    bar.update(19.5, 0);
                    pos = alg.trigger(bar);
                    Assert::AreEqual(0, pos);
                }
            }
            {
                bar_t bar(calendar_time_t(), 19, 30);
                bar.update(11, 0);
                algorithm_t alg(0.007, 0.1, 4, 10, _init_bars());
                auto pos = alg.trigger(bar);
                Assert::AreEqual(-1, pos);
            }
            {
                bar_t bar(calendar_time_t(), 9, 30);
                bar.update(1, 0);
                algorithm_t alg(0.007, 0.1, 4, 10, _init_bars());
                auto pos = alg.trigger(bar);
                Assert::AreEqual(-1, pos);
            }
            {
                bar_t bar(calendar_time_t(), 9, 31);
                bar.update(1, 0);
                algorithm_t alg(0.007, 0.1, 4, 10, _init_bars(false));
                auto pos = alg.trigger(bar);
                Assert::AreEqual(-1, pos);
            }
		}
	};
}