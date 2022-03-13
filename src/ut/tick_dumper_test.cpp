#include "stdafx.h"
#include "CppUnitTest.h"

#include "fs_utils.h"
#include <ploutus/sim/exchange_t.h>
#include <ploutus/pricer/tick_dumper_t.h>
#include <ploutus/db/filesys/db_t.h>
#include <boost/filesystem.hpp>
#include <vector>
#include <fstream>
#include <locale>
using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace ploutus::sim;
using namespace ploutus::time;
using namespace ploutus::db::filesys;
using namespace ploutus::pricer;
using namespace ploutus::fix::types;
using namespace boost::filesystem;
using namespace std;

namespace ut
{
	TEST_CLASS(tick_dumper_test)
	{
	public:
		
        TEST_METHOD(tick_dumper_oneday_test)
        {
            exchange_t::time_config_t time_config
            {
                vector < calendar_period_t >
                {
                    calendar_period_t("20140625T08:00:00", "20140625T20:00:00")
                },
                vector < clock_period_t >
                {
                    clock_period_t("09:30:00", "11:30:00"),
                    clock_period_t("13:00:00", "15:00:00")
                },
                millis_t(500)
            };
            exchange_t::mean_config_t mean_config;
            auto simex = shared_ptr<exchange_t>(new exchange_t(time_config, mean_config));
            auto tmp_path = temp_directory_path() / unique_path();
            {
                shared_ptr<db_t> db(new db_t(tmp_path));
                auto dumper = tick_dumper_t::new_tick_dumper(
                    simex, db, "cu1607");
                simex->sim();
                simex.reset();
                dumper.reset();
            }
           Assert::IsTrue(_compare_twofolder(
               tmp_path,
               "../ut/tick_dumper_test_golden"));
           remove_all(tmp_path);
        }

        TEST_METHOD(oitick_dumper_oneday_test)
        {
            exchange_t::time_config_t time_config
            {
                vector < calendar_period_t >
                {
                    calendar_period_t("20140625T08:00:00", "20140625T20:00:00")
                },
                vector < clock_period_t >
                {
                    clock_period_t("09:30:00", "11:30:00"),
                    clock_period_t("13:00:00", "15:00:00")
                },
                millis_t(500)
            };
            exchange_t::mean_config_t mean_config;
            auto simex = shared_ptr<exchange_t>(new exchange_t(time_config, mean_config, true));
            auto tmp_path = temp_directory_path() / unique_path();
            {
                shared_ptr<db_t> db(new db_t(tmp_path));
                auto dumper = oitick_dumper_t::new_oitick_dumper(
                    simex, db, "cu1607");
                simex->sim();
                simex.reset();
                dumper.reset();
            }
           Assert::IsTrue(_compare_twofolder(
               tmp_path,
               "../ut/oitick_dumper_test_golden"));
           remove_all(tmp_path);
        }
	};
}