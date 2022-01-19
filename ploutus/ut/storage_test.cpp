#include "stdafx.h"
#include "CppUnitTest.h"
#include "fs_utils.h"
#include <ploutus/db/filesys/storage_t.h>
#include <boost/filesystem.hpp>
#include <ploutus/pricer/tick_t.h>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace ploutus::db;
using namespace ploutus::db::filesys;
using namespace ploutus::pricer;
using namespace ploutus::time;
using namespace boost::filesystem;

namespace ut
{
    TEST_CLASS(storage_test)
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
        TEST_METHOD(sto_test)
        {
            auto tmp_path = temp_directory_path() / unique_path();
            {
                storage_t sto(tmp_path);
                auto j1 = sto.get_journal(storage_t::type_ptr_t(new tick_type_t));
                auto j2 = sto.get_journal(storage_t::type_ptr_t(new bar30m_type_t));
                j1->append(journal_i::entry_ptr_t(new tick_t(
                    calendar_time_t("20140628T15:20:00"),
                    0, 1, 2, 7, 8, 9)));
                j2->append(journal_i::entry_ptr_t(new tick_t(
                    calendar_time_t("200801020T09:09:09.999"),
                    3, 4, 5, 6, 7, 8)));
            }
            Assert::IsTrue(
                _compare_twofolder(
                    tmp_path,
                    path("../ut/storage_test_golden/sto_test")));
            remove_all(tmp_path);
        }
    };
}