#include "stdafx.h"
#include "CppUnitTest.h"
#include <ploutus/utils/csv_t.h>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace ploutus::utils;
using namespace boost::filesystem;
using namespace std;

namespace ut
{
	TEST_CLASS(csv_test)
	{
	public:
		TEST_METHOD(rowcol_test)
		{
            string str =
R"(000001, >=100 , 100.00, 1000, b, , si
 600001, < 100, 100.00, 1000,bi , b b )";
            csv_t csv(str);
            int i = 0;
            while (auto row = csv.next_row())
            {
                if (i == 0)
                {
                    Assert::AreEqual(size_t(7), row.col_num());
                    Assert::IsTrue(row.as_string(0) == "000001");
                    Assert::IsTrue(row.as_string(1) == ">=100");
                    Assert::IsTrue(row.as_double(2) == 100.00);
                    Assert::IsTrue(row.as_uint(3) == 1000);
                    Assert::IsTrue(row.as_string(4) == "b");
                    Assert::IsTrue(row.as_string(5) == "");
                    Assert::IsTrue(row.as_string(6) == "si");
                }
                if (i == 1)
                {
                    Assert::AreEqual(size_t(6), row.col_num());
                    Assert::IsTrue(row.as_string(0) == "600001");
                    Assert::IsTrue(row.as_string(1) == "< 100");
                    Assert::IsTrue(row.as_double(2) == 100.00);
                    Assert::IsTrue(row.as_uint(3) == 1000);
                    Assert::IsTrue(row.as_string(4) == "bi");
                    Assert::IsTrue(row.as_string(5) == "b b");
                }
                ++i;
            }
            Assert::AreEqual(2, i);
		}
	};
}