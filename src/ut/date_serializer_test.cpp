#include "stdafx.h"
#include "CppUnitTest.h"
#include <ploutus/utils/date_serializer_t.h>
#include <ploutus/pricer/tick_t.h>
#include <boost/filesystem.hpp>
#include <sstream>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace ploutus::utils;
using namespace ploutus::i;
using namespace ploutus::pricer;
using namespace ploutus::time;
using namespace boost::filesystem;
using namespace std;

namespace ut
{
	TEST_CLASS(date_serializer_test)
	{
	public:
        class str_serializer_t : public serializer_i, public deserializer_i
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
            virtual void do_absorb(double & d) final
            {
                ss_ >> d;
            }
            virtual void do_absorb(uint64_t & d) final
            {
                ss_ >> d;
            }
            virtual void do_absorb(int64_t & d) final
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

		TEST_METHOD(ds_test)
		{
            auto tmp_path = temp_directory_path() / unique_path();
            {
                tick_t t1(calendar_time_t("20140629T08:00:00"),
                    11, 22, 33, 44, 55, 66);
                tick_t t2(calendar_time_t("20140629T20:00:00"),
                    666, 555, 333, 444, 222, 111);
                tick_t t3(calendar_time_t("20140630T08:00:00"),
                    123, 456, 789, 012, 345, 678);
                date_serializer_t ds(tmp_path);
                t1.serialize(ds);
                t2.serialize(ds);
                t3.serialize(ds);
                Assert::IsTrue(exists(tmp_path / (string("20140629") + ".txt")));
                Assert::IsTrue(exists(tmp_path / (string("20140630") + ".txt")));
            }
            {
                tick_t t1, t2, t3;
                date_deserializer_t dd1(tmp_path, "20140629"), dd2(tmp_path, "20140630");
                t1.deserialize(dd1);
                t2.deserialize(dd1);
                t3.deserialize(dd2);
                str_serializer_t ss;
                t1.serialize(ss);
                t2.serialize(ss);
                t3.serialize(ss);
                Assert::AreEqual(string(" 20140629 08:00:00.000 11 22 33 44 55 66 20140629 20:00:00.000 666 555 333 444 222 111 20140630 08:00:00.000 123 456 789 10 345 678"), ss.get());
            }
            remove_all(tmp_path);
        }
        TEST_METHOD(ds_tag_test)
        {
            auto tmp_path = temp_directory_path() / unique_path();
            {
                tick_t t1(calendar_time_t("20140629T08:00:00"),
                    11, 22, 33, 44, 55, 66);
                tick_t t2(calendar_time_t("20140629T20:00:00"),
                    666, 555, 333, 444, 222, 111);
                tick_t t3(calendar_time_t("20140630T08:00:00"),
                    123, 456, 789, 012, 345, 678);
                date_serializer_t ds(tmp_path, "30min");
                t1.serialize(ds);
                t2.serialize(ds);
                t3.serialize(ds);
                Assert::IsTrue(exists(tmp_path / (string("20140629.30min") + ".txt")));
                Assert::IsTrue(exists(tmp_path / (string("20140630.30min") + ".txt")));
            }
            {
                tick_t t1, t2, t3;
                date_deserializer_t 
                    dd1(tmp_path, "20140629", "30min"),
                    dd2(tmp_path, "20140630", "30min");
                t1.deserialize(dd1);
                t2.deserialize(dd1);
                t3.deserialize(dd2);
                str_serializer_t ss;
                t1.serialize(ss);
                t2.serialize(ss);
                t3.serialize(ss);
                Assert::AreEqual(string(" 20140629 08:00:00.000 11 22 33 44 55 66 20140629 20:00:00.000 666 555 333 444 222 111 20140630 08:00:00.000 123 456 789 10 345 678"), ss.get());
            }
            remove_all(tmp_path);
        }
        TEST_METHOD(ds_empty_test)
        {
            auto tmp_path = temp_directory_path() / unique_path();
            {
                date_serializer_t ds(tmp_path);
                date_serializer_t ds2(tmp_path, "abs");
            }
            Assert::IsFalse(exists(tmp_path));
        }
	};
}