#include "stdafx.h"
#include "CppUnitTest.h"
#include "fs_utils.h"
#include <ploutus/db/filesys/journal_t.h>
#include <boost/filesystem.hpp>
#include <ploutus/pricer/tick_t.h>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace ploutus::db::filesys;
using namespace ploutus::db;
using namespace ploutus::pricer;
using namespace ploutus::time;
using namespace boost::filesystem;
using namespace std;
namespace ut
{
	TEST_CLASS(journal_test)
	{
	public:
		
        class tick_type_t : public etype_i
        {
        public:
            virtual std::string tag() const final
            {
                return "tick";
            }
            virtual std::shared_ptr<entry_i> new_entry() const final
            {
                return std::shared_ptr<entry_i>(new tick_t);
            }

        };

		TEST_METHOD(jnl_test)
		{
            auto tmp_path = temp_directory_path() / unique_path();
            {
                journal_t journal(journal_t::type_ptr_t(new tick_type_t),
                    tmp_path);

                journal.append(shared_ptr<tick_t>(
                    new tick_t(
                    calendar_time_t("20140628T15:20:00"),
                    0, 1, 2, 7, 8, 9)));
                journal.append(shared_ptr<tick_t>(
                    new tick_t(
                    calendar_time_t("20140628T17:20:00"),
                    1, 2, 3, 6, 7, 8)));
                journal.append(shared_ptr<tick_t>(
                    new tick_t(
                    calendar_time_t("20140628T19:20:00"),
                    2, 3, 4, 5, 6, 7)));
                journal.append(shared_ptr<tick_t>(
                    new tick_t(
                    calendar_time_t("20140630T08:20:00"),
                    3, 4, 5, 4, 5, 6)));
                journal.append(shared_ptr<tick_t>(
                    new tick_t(
                    calendar_time_t("20140630T10:20:00"),
                    4, 5, 6, 3, 4, 5)));
                journal.append(shared_ptr<tick_t>(
                    new tick_t(
                    calendar_time_t("20140703T10:20:10"),
                    5, 6, 7, 2, 3, 4)));
                journal.append(shared_ptr<tick_t>(
                    new tick_t(
                    calendar_time_t("20140703T20:20:00"),
                    6, 7, 8, 1, 2, 3)));
                journal.append(shared_ptr<tick_t>(
                    new tick_t(
                    calendar_time_t("20140703T22:33:44.555"),
                    7.1, 8, 9.3, 0, 2.8, 3)));
                journal.append(shared_ptr<tick_t>(
                    new tick_t(
                    calendar_time_t("20140703T22:33:44.555"),
                    8.1, 8, 9.3, 0, 2.8, 3)));
                journal.append(shared_ptr<tick_t>(
                    new tick_t(
                    calendar_time_t("20140703T17:33:44.555"),
                    9.1, 8, 9.3, 0, 2.8, 3)));
                journal.append(shared_ptr<tick_t>(
                    new tick_t(
                    calendar_time_t("20140630T17:33:44.555"),
                    10.1, 8, 9.3, 0, 2.8, 3)));
                Assert::IsTrue(_compare_twofolder(tmp_path, path("../ut/journal_test_golden/jnl_test")));
            
                auto ts = journal.tail<tick_t>(0);
                Assert::AreEqual(size_t(0), ts.size());
                ts = journal.tail<tick_t>(1);
                for (auto & t : ts)
                {
                    Assert::IsTrue(*t == tick_t(calendar_time_t("20140703T22:33:44.555"),
                        7.1, 8, 9.3, 0, 2.8, 3));
                }
                ts = journal.tail<tick_t>(2);
                Assert::AreEqual(size_t(2), ts.size());
                Assert::IsTrue(*ts[1] == tick_t(calendar_time_t("20140703T22:33:44.555"),
                    7.1, 8, 9.3, 0, 2.8, 3));
                Assert::IsTrue(*ts[0] == tick_t(calendar_time_t("20140703T20:20:00"),
                    6, 7, 8, 1, 2, 3));
                ts = journal.tail<tick_t>(4);
                Assert::AreEqual(size_t(4), ts.size());
                Assert::IsTrue(*ts[3] == tick_t(calendar_time_t("20140703T22:33:44.555"),
                    7.1, 8, 9.3, 0, 2.8, 3));
                Assert::IsTrue(*ts[2] == tick_t(calendar_time_t("20140703T20:20:00"),
                    6, 7, 8, 1, 2, 3));
                Assert::IsTrue(*ts[1] == tick_t(calendar_time_t("20140703T10:20:10"),
                    5, 6, 7, 2, 3, 4));
                Assert::IsTrue(*ts[0] == tick_t(calendar_time_t("20140630T10:20:00"),
                    4, 5, 6, 3, 4, 5));

                ts = journal.tail<tick_t>(8);
                Assert::AreEqual(size_t(8), ts.size());
                Assert::IsTrue(*ts[7] == tick_t(calendar_time_t("20140703T22:33:44.555"),
                    7.1, 8, 9.3, 0, 2.8, 3));
                Assert::IsTrue(*ts[6] == tick_t(calendar_time_t("20140703T20:20:00"),
                    6, 7, 8, 1, 2, 3));
                Assert::IsTrue(*ts[5] == tick_t(calendar_time_t("20140703T10:20:10"),
                    5, 6, 7, 2, 3, 4));
                Assert::IsTrue(*ts[4] == tick_t(calendar_time_t("20140630T10:20:00"),
                    4, 5, 6, 3, 4, 5));
                Assert::IsTrue(*ts[3] == tick_t(calendar_time_t("20140630T08:20:00"),
                    3, 4, 5, 4, 5, 6));
                Assert::IsTrue(*ts[2] == tick_t(calendar_time_t("20140628T19:20:00"),
                    2, 3, 4, 5, 6, 7));
                Assert::IsTrue(*ts[1] == tick_t(calendar_time_t("20140628T17:20:00"),
                    1, 2, 3, 6, 7, 8));
                Assert::IsTrue(*ts[0] == tick_t(calendar_time_t("20140628T15:20:00"),
                    0, 1, 2, 7, 8, 9));
                ts = journal.tail<tick_t>(10);
                Assert::AreEqual(size_t(8), ts.size());
                Assert::IsTrue(*ts[7] == tick_t(calendar_time_t("20140703T22:33:44.555"),
                    7.1, 8, 9.3, 0, 2.8, 3));
                Assert::IsTrue(*ts[6] == tick_t(calendar_time_t("20140703T20:20:00"),
                    6, 7, 8, 1, 2, 3));
                Assert::IsTrue(*ts[5] == tick_t(calendar_time_t("20140703T10:20:10"),
                    5, 6, 7, 2, 3, 4));
                Assert::IsTrue(*ts[4] == tick_t(calendar_time_t("20140630T10:20:00"),
                    4, 5, 6, 3, 4, 5));
                Assert::IsTrue(*ts[3] == tick_t(calendar_time_t("20140630T08:20:00"),
                    3, 4, 5, 4, 5, 6));
                Assert::IsTrue(*ts[2] == tick_t(calendar_time_t("20140628T19:20:00"),
                    2, 3, 4, 5, 6, 7));
                Assert::IsTrue(*ts[1] == tick_t(calendar_time_t("20140628T17:20:00"),
                    1, 2, 3, 6, 7, 8));
                Assert::IsTrue(*ts[0] == tick_t(calendar_time_t("20140628T15:20:00"),
                    0, 1, 2, 7, 8, 9));
            }
            remove_all(tmp_path);
		}
        TEST_METHOD(jnl_empty_test)
        {
            auto tmp_path = temp_directory_path() / unique_path();
            {
                journal_t journal(journal_t::type_ptr_t(new tick_type_t),
                    tmp_path);
                auto ts = journal.tail<tick_t>(2);
                Assert::AreEqual(size_t(0), ts.size());
                Assert::IsFalse(exists(tmp_path));
            }
            remove_all(tmp_path);
        }
        class bar30m_type_t : public etype_i
        {
        public:
            virtual std::string tag() const final
            {
                return "30m";
            }
            virtual std::shared_ptr<entry_i> new_entry() const final
            {
                return std::shared_ptr<entry_i>(new tick_t);
            }
        };
        TEST_METHOD(jnl_tag_test)
        {
            auto tmp_path = temp_directory_path() / unique_path();
            {
                journal_t journal(journal_t::type_ptr_t(new bar30m_type_t),
                    tmp_path);

                journal.append(shared_ptr<tick_t>(
                    new tick_t(
                    calendar_time_t("20140628T15:20:00"),
                    0, 1, 2, 7, 8, 9)));
                journal.append(shared_ptr<tick_t>(
                    new tick_t(
                    calendar_time_t("20140628T17:20:00"),
                    1, 2, 3, 6, 7, 8)));
                journal.append(shared_ptr<tick_t>(
                    new tick_t(
                    calendar_time_t("20140628T19:20:00"),
                    2, 3, 4, 5, 6, 7)));
                journal.append(shared_ptr<tick_t>(
                    new tick_t(
                    calendar_time_t("20140630T08:20:00"),
                    3, 4, 5, 4, 5, 6)));
                journal.append(shared_ptr<tick_t>(
                    new tick_t(
                    calendar_time_t("20140630T10:20:00"),
                    4, 5, 6, 3, 4, 5)));
                journal.append(shared_ptr<tick_t>(
                    new tick_t(
                    calendar_time_t("20140703T10:20:10"),
                    5, 6, 7, 2, 3, 4)));
                journal.append(shared_ptr<tick_t>(
                    new tick_t(
                    calendar_time_t("20140703T20:20:00"),
                    6, 7, 8, 1, 2, 3)));
                journal.append(shared_ptr<tick_t>(
                    new tick_t(
                    calendar_time_t("20140703T22:33:44.555"),
                    7.1, 8, 9.3, 0, 2.8, 3)));
                journal.append(shared_ptr<tick_t>(
                    new tick_t(
                    calendar_time_t("20140703T22:33:44.555"),
                    8.1, 8, 9.3, 0, 2.8, 3)));
                journal.append(shared_ptr<tick_t>(
                    new tick_t(
                    calendar_time_t("20140703T17:33:44.555"),
                    9.1, 8, 9.3, 0, 2.8, 3)));
                journal.append(shared_ptr<tick_t>(
                    new tick_t(
                    calendar_time_t("20140630T17:33:44.555"),
                    10.1, 8, 9.3, 0, 2.8, 3)));
                Assert::IsTrue(_compare_twofolder(
                    tmp_path,
                    path("../ut/journal_test_golden/jnl_test"),
                    false));
                Assert::IsTrue(exists(tmp_path / "20140628.30m.txt"));
                auto ts = journal.tail<tick_t>(2);
                Assert::AreEqual(size_t(2), ts.size());
                Assert::IsTrue(*ts[1] == tick_t(calendar_time_t("20140703T22:33:44.555"),
                    7.1, 8, 9.3, 0, 2.8, 3));
                Assert::IsTrue(*ts[0] == tick_t(calendar_time_t("20140703T20:20:00"),
                    6, 7, 8, 1, 2, 3));
            }
            remove_all(tmp_path);

        }
	};
}