/* 2014 Zhenyu Wu
 * All rights reserved.
 */
#ifndef __PLOUTUS_OS_TIMER_T__
#define __PLOUTUS_OS_TIMER_T__
#include <boost/intrusive/set.hpp>
#include <chrono>
#include <memory>
#include <mutex>
#include <condition_variable>

namespace ploutus
{
    namespace os
    {
        struct timer_abs_tag;
        struct timer_tag;
        class timer_i
            : public boost::intrusive::set_base_hook<boost::intrusive::tag<timer_abs_tag>>,
            public boost::intrusive::set_base_hook<boost::intrusive::tag<timer_tag>>
        {
        public:
            typedef std::chrono::milliseconds millis_t;
        public:
            static bool init(void);
            static void fini(void);

            timer_i();
            bool start(const millis_t & interval);
            void stop();
            virtual ~timer_i();
        private:
            virtual void ontime() = 0;
            bool try_waiting();
            void done();
            void wait_done();
            void cancel();
        private:
            class timer_sys_t;
            static timer_sys_t * _sys;
#ifdef __GNUC__
            std::chrono::steady_clock::time_point abs_;
#else
            std::chrono::monotonic_clock::time_point abs_;
#endif
            std::mutex mutex_;
            std::condition_variable cv_;
            bool done_;
        };
    }
}

#endif
