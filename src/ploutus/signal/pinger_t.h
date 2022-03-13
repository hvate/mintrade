/* 2016 Zhenyu Wu
 * All rights reserved.
 */
#ifndef __PLOUTUS_SIGNAL_PINGER_T__
#define __PLOUTUS_SIGNAL_PINGER_T__

#include "batcher_i.h"
#include "src/ploutus/i/receptor_i.h"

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

            public:
                void bingo(); 
                virtual void start() override;
                virtual void stop() override;

            private:
                std::atomic<bool> need_ping_;
                std::atomic<uint32_t> op_count_;
                std::shared_ptr<i::receptor_i> receptor_;
        };
    }
}

#endif
