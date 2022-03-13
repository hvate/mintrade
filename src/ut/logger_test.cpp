#include "stdafx.h"
#include "CppUnitTest.h"

#include <boost/tokenizer.hpp>
#include <boost/filesystem.hpp>

#include <ploutus/log/logger_t.h>
#include <ploutus/i/serializer_i.h>

#include <vector>
#include <fstream>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace ploutus::log;
using namespace ploutus::time;
using namespace boost::filesystem;
using namespace std;

namespace ut
{
    class serializer_t : public ploutus::i::serializer_i
    {
    public:
        serializer_t() = default;
        virtual ~serializer_t() = default;
        std::string output() const
        {
            return output_;
        }
        void clear()
        {
            output_.clear();
        }
    private:
        virtual void do_emit(const double & v) final
        {
            output_ += std::to_string(v) + " ";
        }
        virtual void do_emit(const int64_t & v) final
        {
            output_ += std::to_string(v) + " ";
        }
        virtual void do_emit(const uint64_t & v) final
        {
            output_ += std::to_string(v) + " ";
        }
        virtual void do_emit(const std::string & v) final
        {
            output_ += v + " ";
        }
    private:
        std::string output_;
    };
	TEST_CLASS(logger_test)
	{
	public:
		TEST_METHOD(lg_test)
		{
            {
                shared_ptr<serializer_t> s(new serializer_t());
                logger_t logger(s, logger_t::level_t::INFO);
                auto now = calendar_time_t::local_time();
                logger.info("aaa", 123, 456ul, 789.1);
                auto str = s->output();
                boost::tokenizer<boost::char_separator<char>> toker(str, boost::char_separator<char>(" "));
                vector<string> toks(toker.begin(), toker.end());
                Assert::AreEqual(size_t(7), toks.size());
                auto time = calendar_time_t(toks[0], toks[1]);
                Assert::IsTrue(now.date() == time.date());
                Assert::IsTrue((time.time() - now.time()) < boost::posix_time::seconds(1));
                Assert::AreEqual(string("[INFO]"), toks[2]);
                Assert::AreEqual(string("aaa"), toks[3]);
                Assert::AreEqual(string("123"), toks[4]);
                Assert::AreEqual(string("456"), toks[5]);
                Assert::AreEqual(string("789.100000"), toks[6]);
            }
            {
                shared_ptr<serializer_t> s(new serializer_t());
                logger_t logger(s, logger_t::level_t::ERRO);
                auto now = calendar_time_t::local_time();
                logger.info("aaa", 123, 456ul, 789.1);
                auto str = s->output();
                Assert::AreEqual(string(), str);
                logger.erro("aaa", 123, 456ul, 789.1);
                str = s->output();
                boost::tokenizer<boost::char_separator<char>> toker(str, boost::char_separator<char>(" "));
                vector<string> toks(toker.begin(), toker.end());
                Assert::AreEqual(size_t(7), toks.size());
                auto time = calendar_time_t(toks[0], toks[1]);
                Assert::IsTrue(now.date() == time.date());
                Assert::IsTrue((time.time() - now.time()) < boost::posix_time::seconds(1));
                Assert::AreEqual(string("[ERROR]"), toks[2]);
                Assert::AreEqual(string("aaa"), toks[3]);
                Assert::AreEqual(string("123"), toks[4]);
                Assert::AreEqual(string("456"), toks[5]);
                Assert::AreEqual(string("789.100000"), toks[6]);
            }
		}

	};
}
