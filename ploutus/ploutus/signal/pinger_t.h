/* 2016 Zhenyu Wu
 * All rights reserved.
 */
#ifndef __PLOUTUS_SIGNAL_PINGER_T__
#define __PLOUTUS_SIGNAL_PINGER_T__

#include "../i/receptor_i.h"
#include "batcher_i.h"

#include <memory>
#include <atomic>

namespace ploutus
{
    namespace signal
    {
        class pinger_t final: public batcher_i
        {
            public:
                pinger_t(const std::shared_ptr<i::receptor_i> & receptor);
                ~pinger_t(void);
                pinger_t(const pinger_t &) = delete;
                pinger_t & operator = (const pinger_t &) = delete;

                virtual void start() override;
                virtual void stop() override;
                void bingo(); 

            private:
                std::shared_ptr<i::receptor_i> receptor_;
                std::atomic<uint32_t> op_count_;
                std::atomic<bool> need_ping_;
        };
    }
}

#endif
