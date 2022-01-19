/* 2016 Zhenyu Wu
 * All rights reserved.
 */
#ifndef __PLOUTUS_SIGNAL_CACHER_T__
#define __PLOUTUS_SIGNAL_CACHER_T__

#include "../i/receptor_i.h"
#include "market_data_t.h"
#include "signal_t.h"
#include "pinger_t.h"

#include <atomic>
#include <memory>
#include <mutex>

namespace ploutus
{
    namespace signal
    {
        class cacher_t final: public i::receptor_i
        {
            public:
                cacher_t(
                        const std::shared_ptr<i::receptor_i> & receptor,
                        const std::shared_ptr<pinger_t> & pinger);
                ~cacher_t(void);
                cacher_t(const cacher_t &) = delete;
                cacher_t & operator = (const cacher_t &) = delete;

                virtual void recv(const protobuf::msg_t & msg) override;
            private:
                std::shared_ptr<i::receptor_i> receptor_;
                std::shared_ptr<pinger_t> pinger_;
                signal_t signal_;
        };

        class md_cacher_t final: public i::receptor_i
        {
            public:
                md_cacher_t(
                        const std::shared_ptr<i::receptor_i> & receptor,
                        const std::shared_ptr<pinger_t> & pinger);
                ~md_cacher_t(void);
                md_cacher_t(const cacher_t &) = delete;
                md_cacher_t & operator = (const cacher_t &) = delete;

                virtual void recv(const protobuf::msg_t & msg) override;
            private:
                std::shared_ptr<i::receptor_i> receptor_;
                std::shared_ptr<pinger_t> pinger_;
                market_data_t md_;
        };
    }
}

#endif
