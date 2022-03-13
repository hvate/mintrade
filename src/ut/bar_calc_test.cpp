#include "stdafx.h"
#include "CppUnitTest.h"
#include "fs_utils.h"
#include <ploutus/pricer/bar_calc_i.h>
#include <ploutus/i/sender_i.h>
#include <ploutus/sim/exchange_t.h>
#include <boost/filesystem.hpp>
#include <fstream>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace ploutus::pricer;
using namespace ploutus::time;
using namespace ploutus::i;
using namespace ploutus::sim;
using namespace std;
using namespace boost::filesystem;

namespace ut
{
    class bar_dumper_t : public bar_calc_i
    {
    public:
        bar_dumper_t(
            const clock_periods_t & opens_perday,
            const duration_t & interval,
            const path & filename):
            bar_calc_i(opens_perday, interval),
            ofs_(filename.string())
        {
            assert(ofs_);
        }
        ~bar_dumper_t()
        {
            done();
        }
        static std::shared_ptr<bar_dumper_t> new_bar_dumper(
            shared_ptr<sender_i> sender,
            const std::string & instr,
            const clock_periods_t & opens_perday,
            const duration_t & interval,
            const path & filename)
        {
            auto req = bar_calc_i::new_req(instr);
            auto dumper = shared_ptr<bar_dumper_t>(
                new bar_dumper_t(opens_perday, interval, filename));
            sender->send(req, dumper);
            return dumper;
        }
    private:
        virtual void do_handle_bar(bar_ptr_t bar) override
        {
            ofs_ << string(bar->get_time()) << " "
                << bar->get_open() << " "
                << bar->get_close() << " "
                << bar->get_high() << " "
                << bar->get_low() << " "
                << bar->get_volume() << endl;
        }
    private:
        ofstream ofs_;
    };
	TEST_CLASS(bar_calc_test)
	{
	public:
        static inline bool _compare_goldfile(const path & gen_file, const path & gold)
        {
            const auto gold_file = path("..\\ut\\bar_calc_gold") / gold;
            return _compare_twofile(gen_file, gold_file);

        }
		TEST_METHOD(bc_one_day)
		{
            auto tmp_path = temp_directory_path() / unique_path();
            auto gen_file = tmp_path / "gen.txt";
            {
                exchange_t::time_config_t time_config
                {
                    vector < calendar_period_t >
                    {
                        calendar_period_t("20140625T08:00:00", "20140625T20:00:00")
                    },
                    vector < clock_period_t >
                    {
                        clock_period_t("09:30:00", "11:15:00"),
                        clock_period_t("13:15:00", "15:00:00")
                    },
                    millis_t(500)
                };
                exchange_t::mean_config_t mean_config;
                auto simex = shared_ptr<exchange_t>(new exchange_t(time_config, mean_config));
                create_directories(tmp_path);
                clock_periods_t periods_perday = 
                    vector<clock_period_t>
                    {
                        clock_period_t("09:30:00", "11:15:00"),
                        clock_period_t("13:15:00", "15:00:00")
                    };
                auto dumper = bar_dumper_t::new_bar_dumper(
                    simex, "xx1234", periods_perday, minutes_t(30), gen_file);
                simex->sim();
            }
            Assert::IsTrue(_compare_goldfile(gen_file, "bc_one_day.txt"));
            remove_all(tmp_path);
		}
		TEST_METHOD(bc_one_day_end_early)
		{
            auto tmp_path = temp_directory_path() / unique_path();
            auto gen_file = tmp_path / "gen.txt";
            {
                exchange_t::time_config_t time_config
                {
                    vector < calendar_period_t >
                    {
                        calendar_period_t("20140625T08:00:00", "20140625T20:00:00")
                    },
                    vector < clock_period_t >
                    {
                        clock_period_t("09:30:00", "11:15:00"),
                        clock_period_t("13:15:00", "15:00:00")
                    },
                    millis_t(500)
                };
                exchange_t::mean_config_t mean_config;
                auto simex = shared_ptr<exchange_t>(new exchange_t(time_config, mean_config));
                create_directories(tmp_path);
                clock_periods_t periods_perday = 
                    vector<clock_period_t>
                    {
                        clock_period_t("09:30:00", "11:15:00"),
                        clock_period_t("13:15:00", "14:45:00")
                    };
                auto dumper = bar_dumper_t::new_bar_dumper(
                    simex, "xx1234", periods_perday, minutes_t(30), gen_file);
                simex->sim();
            }
            Assert::IsTrue(_compare_goldfile(gen_file, "bc_one_day_end_early.txt"));
            remove_all(tmp_path);
		}
		TEST_METHOD(bc_one_day_end_late)
		{
            auto tmp_path = temp_directory_path() / unique_path();
            auto gen_file = tmp_path / "gen.txt";
            {
                exchange_t::time_config_t time_config
                {
                    vector < calendar_period_t >
                    {
                        calendar_period_t("20140625T08:00:00", "20140625T20:00:00")
                    },
                    vector < clock_period_t >
                    {
                        clock_period_t("09:30:00", "11:15:00"),
                        clock_period_t("13:15:00", "14:45:00")
                    },
                    millis_t(500)
                };
                exchange_t::mean_config_t mean_config;
                auto simex = shared_ptr<exchange_t>(new exchange_t(time_config, mean_config));
                create_directories(tmp_path);
                clock_periods_t periods_perday = 
                    vector<clock_period_t>
                    {
                        clock_period_t("09:30:00", "11:15:00"),
                        clock_period_t("13:15:00", "15:00:00")
                    };
                auto dumper = bar_dumper_t::new_bar_dumper(
                    simex, "xx1234", periods_perday, minutes_t(30), gen_file);
                simex->sim();
            }
            Assert::IsTrue(_compare_goldfile(gen_file, "bc_one_day_end_late.txt"));
            remove_all(tmp_path);
		}
		TEST_METHOD(bc_one_day_beg_early)
		{
            auto tmp_path = temp_directory_path() / unique_path();
            auto gen_file = tmp_path / "gen.txt";
            {
                exchange_t::time_config_t time_config
                {
                    vector < calendar_period_t >
                    {
                        calendar_period_t("20140625T08:00:00", "20140625T20:00:00")
                    },
                    vector < clock_period_t >
                    {
                        clock_period_t("09:30:00", "11:15:00"),
                        clock_period_t("13:15:00", "15:00:00")
                    },
                    millis_t(500)
                };
                exchange_t::mean_config_t mean_config;
                auto simex = shared_ptr<exchange_t>(new exchange_t(time_config, mean_config));
                create_directories(tmp_path);
                clock_periods_t periods_perday = 
                    vector<clock_period_t>
                    {
                        clock_period_t("09:15:00", "11:15:00"),
                        clock_period_t("13:15:00", "15:00:00")
                    };
                auto dumper = bar_dumper_t::new_bar_dumper(
                    simex, "xx1234", periods_perday, minutes_t(30), gen_file);
                simex->sim();
            }
            Assert::IsTrue(_compare_goldfile(gen_file, "bc_one_day_beg_early.txt"));
            remove_all(tmp_path);
		}
		TEST_METHOD(bc_one_day_beg_late)
		{
            auto tmp_path = temp_directory_path() / unique_path();
            auto gen_file = tmp_path / "gen.txt";
            {
                exchange_t::time_config_t time_config
                {
                    vector < calendar_period_t >
                    {
                        calendar_period_t("20140625T08:00:00", "20140625T20:00:00")
                    },
                    vector < clock_period_t >
                    {
                        clock_period_t("09:30:00", "11:15:00"),
                        clock_period_t("13:15:00", "15:00:00")
                    },
                    millis_t(500)
                };
                exchange_t::mean_config_t mean_config;
                auto simex = shared_ptr<exchange_t>(new exchange_t(time_config, mean_config));
                create_directories(tmp_path);
                clock_periods_t periods_perday = 
                    vector<clock_period_t>
                    {
                        clock_period_t("09:45:00", "11:15:00"),
                        clock_period_t("13:15:00", "15:00:00")
                    };
                auto dumper = bar_dumper_t::new_bar_dumper(
                    simex, "xx1234", periods_perday, minutes_t(30), gen_file);
                simex->sim();
            }
            Assert::IsTrue(_compare_goldfile(gen_file, "bc_one_day_beg_late.txt"));
            remove_all(tmp_path);
		}
		TEST_METHOD(bc_one_day_beg_late2)
		{
            auto tmp_path = temp_directory_path() / unique_path();
            auto gen_file = tmp_path / "gen.txt";
            {
                exchange_t::time_config_t time_config
                {
                    vector < calendar_period_t >
                    {
                        calendar_period_t("20140625T10:15:00", "20140625T20:00:00")
                    },
                    vector < clock_period_t >
                    {
                        clock_period_t("09:30:00", "11:15:00"),
                        clock_period_t("13:15:00", "15:00:00")
                    },
                    millis_t(500)
                };
                exchange_t::mean_config_t mean_config;
                auto simex = shared_ptr<exchange_t>(new exchange_t(time_config, mean_config));
                create_directories(tmp_path);
                clock_periods_t periods_perday = 
                    vector<clock_period_t>
                    {
                        clock_period_t("09:30:00", "11:15:00"),
                        clock_period_t("13:15:00", "15:00:00")
                    };
                auto dumper = bar_dumper_t::new_bar_dumper(
                    simex, "xx1234", periods_perday, minutes_t(30), gen_file);
                simex->sim();
            }
            Assert::IsTrue(_compare_goldfile(gen_file, "bc_one_day_beg_late2.txt"));
            remove_all(tmp_path);
		}
		TEST_METHOD(bc_two_day)
		{
            auto tmp_path = temp_directory_path() / unique_path();
            auto gen_file = tmp_path / "gen.txt";
            {
                exchange_t::time_config_t time_config
                {
                    vector < calendar_period_t >
                    {
                        calendar_period_t("20140625T08:00:00", "20140626T20:00:00")
                    },
                    vector < clock_period_t >
                    {
                        clock_period_t("09:30:00", "11:15:00"),
                        clock_period_t("13:15:00", "15:00:00")
                    },
                    millis_t(500)
                };
                exchange_t::mean_config_t mean_config;
                auto simex = shared_ptr<exchange_t>(new exchange_t(time_config, mean_config));
                create_directories(tmp_path);
                clock_periods_t periods_perday = 
                    vector<clock_period_t>
                    {
                        clock_period_t("09:30:00", "11:15:00"),
                        clock_period_t("13:15:00", "15:00:00")
                    };
                auto dumper = bar_dumper_t::new_bar_dumper(
                    simex, "xx1234", periods_perday, minutes_t(30), gen_file);
                simex->sim();
            }
            Assert::IsTrue(_compare_goldfile(gen_file, "bc_two_day.txt"));
            remove_all(tmp_path);
		}
	};
}