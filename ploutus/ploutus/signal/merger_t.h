/* 2016 Zhenyu Wu
 * All rights reserved.
 */
#ifndef __PLOUTUS_SIGNAL_MERGER_T__
#define __PLOUTUS_SIGNAL_MERGER_T__

#include "../i/receptor_i.h"
#include "batcher_i.h"
#include "protobuf/signal_t.pb.h"

#include <memory>
#include <mutex>

namespace ploutus
{
    namespace signal
    {
        class merger_t final:
            public i::receptor_i,
            public batcher_i
        {
            public:
                merger_t(const std::shared_ptr<i::receptor_i> & receptor);
                ~merger_t(void);
                merger_t(const merger_t &) = delete;
                merger_t & operator = (const merger_t &) = delete;

                virtual void start() override;
                virtual void stop() override;
                virtual void recv(const protobuf::msg_t & msg) override;
            private:
                std::shared_ptr<i::receptor_i> receptor_;
                protobuf::signal_t signal_;
                protobuf::signal_t * cur_signal_;
                std::mutex mutex_;
                uint32_t merging_count_;
        };
    }
}

#endif
