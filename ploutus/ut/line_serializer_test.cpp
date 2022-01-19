#include "stdafx.h"
#include "CppUnitTest.h"
#include <ploutus/utils/line_serializer_t.h>
#include <boost/filesystem.hpp>
#include <fstream>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace ploutus::utils;
using namespace boost::filesystem;
using namespace std;

namespace ut
{
	TEST_CLASS(line_serializer_test)
	{
	public:
		TEST_METHOD(ls_test)
		{
            auto tmp_path = temp_directory_path() / unique_path();
            auto out_file = tmp_path / "out.txt";
            {
                line_serializer_t ls(out_file);
                ls.emit("1981").emit(10.7797).commit();
                ls.commit();
                ls.emit(uint64_t(1111)).emit("hahaha").commit();
                ls.commit();
                ls.emit(" ");
                ls.commit();
                ls.emit("\t");
            }
            {
                line_deserializer_t ds(out_file);
                double v;
                using std::string;
                string str;
                ds.refresh().absorb(str).absorb(v).finish();
                Assert::AreEqual(string("1981"), str);
                Assert::AreEqual(10.7797, v);
                ds.refresh().absorb(v).absorb(str).finish();
                Assert::AreEqual(1111., v);
                Assert::AreEqual(string("hahaha"), str);
                Assert::IsTrue(ds.is_end());
            }
            remove_all(tmp_path);
		}
        TEST_METHOD(ls_empty_test)
        {
            auto tmp_path = temp_directory_path() / unique_path();
            auto out_file = tmp_path / "out.txt";
            {
                line_serializer_t ls(out_file);
            }
            Assert::IsFalse(exists(out_file));
            Assert::IsFalse(exists(tmp_path));
        }
        TEST_METHOD(ld_empty_test)
        {
            auto tmp_path = temp_directory_path() / unique_path();
            create_directories(tmp_path);
            {
                auto out_file = tmp_path / "out.txt";
                {
                    ofstream ofs(out_file.string(), ofstream::app);
                    ofs << ' ' << '\t' << '\n';
                }
                line_deserializer_t ld(out_file);
                Assert::IsTrue(ld.is_end());
            }
            remove_all(tmp_path);
        }
        TEST_METHOD(ld_oneline_test)
        {
            auto tmp_path = temp_directory_path() / unique_path();
            create_directories(tmp_path);
            {
                auto out_file = tmp_path / "out.txt";
                {
                    ofstream ofs(out_file.string(), ofstream::app);
                    ofs << "abs";
                }
                line_deserializer_t ld(out_file);
                string abs;
                ld.refresh();
                Assert::IsFalse(ld.is_end());
                ld.absorb(abs);
                Assert::IsFalse(ld.is_end());
                ld.finish();
                Assert::IsTrue(ld.is_end());
            }
            remove_all(tmp_path);
        }
	};
}