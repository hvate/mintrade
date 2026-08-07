/*
 * 2026 Hvate
 * All rights reserved.
 *
 * timer_abs_tag — 本头文件类型与接口声明。
 */
#ifndef __PLOUTUS_OS_TIMER_T__
#define __PLOUTUS_OS_TIMER_T__

#include <mutex>
#include <chrono>
#include <memory>
#include <condition_variable>

namespace ploutus
{
    namespace os
    {
        struct timer_tag;
        struct timer_abs_tag;
        class timer_i
        {
            public:
                typedef std::chrono::milliseconds millis_t;

            public:
                static bool init(void);
                static void fini(void);

                timer_i();
                virtual ~timer_i();
                bool start(const millis_t& interval);
                void stop();

            private:
                void done();
                void cancel();
                void wait_done();
                bool try_waiting();
                virtual void on_time() = 0;

            private:
                class timer_sys_t;
                static timer_sys_t* sys_;

                bool done_;
                std::mutex mutex_;
                std::condition_variable cv_;
                std::chrono::steady_clock::time_point abs_;
        };
    }
}

#endif
