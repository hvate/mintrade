/* 2016 Zhenyu Wu
 * All rights reserved.
 */
#ifndef __PLOUTUS_SIGNAL_ALGORITHM_FACTORY_T__
#define __PLOUTUS_SIGNAL_ALGORITHM_FACTORY_T__

#include "algorithm/algorithm_i.h"
#include <string>
#include <memory>

namespace ploutus
{
    namespace signal
    {
        class algorithm_factory_t
        {
            public:
                static std::shared_ptr<algorithm::algorithm_i> create(
                        const std::string & signal);
        };
    }
}


#endif
