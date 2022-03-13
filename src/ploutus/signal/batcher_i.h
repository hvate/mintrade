/* 2016 Zhenyu Wu
 * All rights reserved.
 */
#ifndef __PLOUTUS_SIGNAL_BATCHER_I__
#define __PLOUTUS_SIGNAL_BATCHER_I__

namespace ploutus
{
    namespace signal
    {
        class batcher_i
        {
            public:
                virtual void start() = 0;
                virtual void stop() = 0;
        };
    }
}

#endif
