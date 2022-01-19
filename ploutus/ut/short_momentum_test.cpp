#include "stdafx.h"
#include "CppUnitTest.h"
#include <ploutus/sim/exchange_t.h>
#include <ploutus/pricer/short_momentum/pricer_t.h>
#include <ploutus/db/filesys/db_t.h>
#include <boost/filesystem.hpp>
#include "fs_utils.h"



using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace ploutus::time;
using namespace ploutus::sim;
using namespace ploutus::pricer::short_momentum;
using namespace ploutus::db::filesys;
using namespace ploutus::db;
using namespace boost::filesystem;
using namespace std;

namespace ut
{
	TEST_CLASS(short_momentum_test)
	{
	public:
		TEST_METHOD(shmm_test)
		{
            exchange_t::time_config_t time_config
            {
                vector < calendar_period_t >
                {
                    calendar_period_t("20140620T08:00:00", "20140621T20:00:00")
                },
                vector < clock_period_t >
                {
                    clock_period_t("09:30:00", "11:30:00"),
                    clock_period_t("13:00:00", "15:00:00")
                },
                seconds_t(5)
            };
            exchange_t::mean_config_t mean_config;
            auto simex = shared_ptr<exchange_t>(new exchange_t(time_config, mean_config));
            auto simtd = shared_ptr<td_exchange_t>(new td_exchange_t());
            auto tmp_path = temp_directory_path() / unique_path();
            auto pricer = pricer_t::new_pricer(
                simex,
                simtd,
                shared_ptr<db_i>(new db_t(tmp_path)),
                "x12345",
                time_config.open_sessions_perday,
                minutes_t(30),
                0.007, 0.1, 4, 10, seconds_t(20));
            simex->sim();
            {

                exchange_t::time_config_t time_config
                {
                    vector < calendar_period_t >
                    {
                        calendar_period_t("20140622T08:00:00", "20140624T20:00:00")
                    },
                    vector < clock_period_t >
                    {
                        clock_period_t("09:30:00", "11:30:00"),
                        clock_period_t("13:00:00", "15:00:00")
                    },
                    seconds_t(5)
                };
                exchange_t::mean_config_t mean_config;
                simex.reset(new exchange_t(time_config, mean_config));
            }
            simex->send(pricer_t::new_req("x12345"), pricer);
            simex->sim();
            simex.reset();
            pricer.reset();
            Assert::IsTrue(
                _compare_twofolder(
                tmp_path,
                path("../ut/short_momentum_test_golden/shmm_test")));
            remove_all(tmp_path);
		}
		TEST_METHOD(shmm_test2)
		{
            exchange_t::time_config_t time_config
            {
                vector < calendar_period_t >
                {
                    calendar_period_t("20140620T08:00:00", "20140621T20:00:00")
                },
                vector < clock_period_t >
                {
                    clock_period_t("09:30:00", "11:30:00"),
                    clock_period_t("13:00:00", "15:00:00")
                },
                seconds_t(5)
            };
            exchange_t::mean_config_t mean_config;
            auto simex = shared_ptr<exchange_t>(new exchange_t(time_config, mean_config));
            auto simtd = shared_ptr<td_exchange_t>(new td_exchange_t());
            auto tmp_path = temp_directory_path() / unique_path();
            pricer_t::new_pricer(
                simex,
                simtd,
                shared_ptr<db_i>(new db_t(tmp_path)),
                "x12345",
                time_config.open_sessions_perday,
                minutes_t(30),
                0.007, 0.1, 4, 10, seconds_t(20));
            simex->sim();
            simex.reset();
            {
                exchange_t::time_config_t time_config
                {
                    vector < calendar_period_t >
                    {
                        calendar_period_t("20140622T08:00:00", "20140624T20:00:00")
                    },
                    vector < clock_period_t >
                    {
                        clock_period_t("09:30:00", "11:30:00"),
                        clock_period_t("13:00:00", "15:00:00")
                    },
                    seconds_t(5)
                };
                exchange_t::mean_config_t mean_config;
                simex.reset(new exchange_t(time_config, mean_config));
            }
            pricer_t::new_pricer(
                simex,
                simtd,
                shared_ptr<db_i>(new db_t(tmp_path)),
                "x12345",
                time_config.open_sessions_perday,
                minutes_t(30),
                0.007, 0.1, 4, 10, seconds_t(20));
            simex->sim();
            simex.reset();
            Assert::IsTrue(
                _compare_twofolder(
                tmp_path,
                path("../ut/short_momentum_test_golden/shmm_test")));
            remove_all(tmp_path);
		}
	};
}