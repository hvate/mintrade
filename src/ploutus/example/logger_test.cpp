
#include "../log/logger_t.h"

#include <memory>

using namespace ploutus;
using namespace ploutus::log;

void test()
{
    //std::shared_ptr p1 = std::make_shared<logger_t>();
    std::string filename("./123log.txt");
    logger_t::reset(filename, logger_t::level_t::INFO);
    logger_t::info("aaa");
    logger_t::info("bbb");
}


int main(int argc, char* argv[])
{
    test();
    return 0;
}
