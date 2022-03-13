#include "stdafx.h"
#include "CppUnitTest.h"
#include "dumper_t.h"
#include "fs_utils.h"
#include <amqp/md_exchange_t.h>
#include <amqp/md_server_t.h>
#include <ploutus/sim/exchange_t.h>
#include <thread>
#include <chrono>
#include <vector>

using namespace amqp;
using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace ploutus::sim;
using namespace ploutus::time;
using namespace ploutus::i;
using namespace ploutus::fix;
using namespace ploutus::fix::types;
using namespace boost::filesystem;
using namespace std;

namespace ut
{
    TEST_CLASS(amqp_exchange_test)
    {
    public:
        static inline bool _compare_goldfile(const path & gen_file, const path & gold)
        {
            const auto gold_file = path("..\\ut\\sim_exchange_test_golden") / gold;
            return _compare_twofile(gen_file, gold_file);

        }
        TEST_METHOD(amqp_one_day)
        {
            bool result = false;
            auto tmp_path = temp_directory_path() / unique_path();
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
                auto server = shared_ptr<md_server_t>(new md_server_t(
                    "localhost",
                    5672,
                    "guest",
                    "guest",
                    simex));
                this_thread::sleep_for(chrono::milliseconds(500));
                shared_ptr<sender_i> amqex(new amqp::md_exchange_t(
                    "localhost",
                    5672,
                    "guest",
                    "guest",
                    1));
                this_thread::sleep_for(chrono::milliseconds(500));
                create_directories(tmp_path);
                auto gen_file = tmp_path / "gen.txt";
                auto dumper = dumper_t::new_dumper(amqex, "cu1607", gen_file.string());
                this_thread::sleep_for(chrono::milliseconds(500));
                simex->sim();
                this_thread::sleep_for(chrono::milliseconds(1000));
                simex.reset();
                server.reset();
                amqex.reset();
                dumper.reset();
                result = _compare_goldfile(gen_file, "simex_ond_day.txt");
            }
            remove_all(tmp_path);
            Assert::IsTrue(result);
        }

        TEST_METHOD(amqp_several_instrs)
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
            auto server = shared_ptr<md_server_t>(new md_server_t(
                "localhost",
                5672,
                "guest",
                "guest",
                simex));
            this_thread::sleep_for(chrono::milliseconds(500));
            auto tmp_path = temp_directory_path() / unique_path();
            shared_ptr<sender_i> amqex(new amqp::md_exchange_t(
                "localhost",
                5672,
                "guest",
                "guest",
                1));
            this_thread::sleep_for(chrono::milliseconds(500));
            create_directories(tmp_path);
            auto gen1_file = tmp_path / "gen1.txt";
            auto gen2_file = tmp_path / "gen2.txt";
            auto gen3_file = tmp_path / "gen3.txt";
            auto dumper1 = dumper_t::new_dumper(amqex, "cu1607", gen1_file.string());
            auto dumper2 = dumper_t::new_dumper(amqex, "cu1607", gen2_file.string());
            auto dumper3 = dumper_t::new_dumper(amqex, "ha5537", gen3_file.string());
            this_thread::sleep_for(chrono::milliseconds(500));
            simex->sim();
            this_thread::sleep_for(chrono::milliseconds(1000));
            simex.reset();
            server.reset();
            amqex.reset();
            dumper1.reset();
            dumper2.reset();
            dumper3.reset();
            bool result1 = _compare_goldfile(gen1_file, "simex_ond_day.txt");
            bool results = _compare_twofile(gen1_file, gen2_file);
            bool resultd = _compare_twofile(gen1_file, gen3_file);
            remove_all(tmp_path);
            Assert::IsTrue(result1);
            Assert::IsTrue(results);
            Assert::IsTrue(!resultd);
        }
    };
}