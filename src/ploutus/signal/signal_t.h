/* 2016 Zhenyu Wu
 * All rights reserved.
 */
#ifndef __PLOUTUS_SIGNAL_SIGNAL_T__
#define __PLOUTUS_SIGNAL_SIGNAL_T__

#include <atomic>
#include <string>

namespace ploutus
{
    namespace signal
    {
        struct signal_t
        {
            std::string name;
            std::atomic<double> value;
            std::atomic<uint64_t> time;
            std::atomic<uint64_t> local_time;
            std::string contract;
            bool is_accept;
        };
    }
}

#endif
