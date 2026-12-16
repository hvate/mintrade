/*
 * 2026 Hvate
 * All rights reserved.
 *
 * timer_i 实现 — 定时线程按到点时刻排序等待，到点后在锁外回调。
 */

#include "timer_i.h"

#include <set>
#include <atomic>
#include <thread>

using namespace ploutus::os;
using std::chrono::milliseconds;

using std::chrono::duration_cast;
typedef std::chrono::steady_clock monotonic_clock;

class timer_i::timer_sys_t
{
    private:
        struct _abs_comparer_t
        {
            bool operator()(const timer_i* t1, const timer_i* t2) const
            {
                return t1->abs_ < t2->abs_;
            }
        };

        struct _timer_comparer_t
        {
            bool operator()(const timer_i* t1, const timer_i* t2) const
            {
                return t1 < t2;
            }
        };

    public:
        timer_sys_t()
          : thread_(&timer_sys_t::do_thread, this), dead_(false)
        {
        }

        bool start(const milliseconds& interval, timer_i& t)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            if (!t.try_waiting()) return false;
            t.abs_ = monotonic_clock::now() + interval;
            abs_ordered_timers_.insert(&t);
            timers_.insert(&t);
            thread_cv_.notify_one();
            return true;
        }

        void stop(timer_i& t)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            auto it = timers_.find(&t);
            if (it != timers_.end())
            {
                auto ptr = *it;
                timers_.erase(it);
                abs_ordered_timers_.erase(ptr);
                ptr->cancel();
            }
            else
            {
                t.wait_done();
            }
        }

        ~timer_sys_t()
        {
            {
                std::unique_lock<std::mutex> lock(mutex_);
                dead_ = true;
                thread_cv_.notify_one();
            }

            thread_.join();
        }

    private:
        void do_thread()
        {
            for (;;)
            {
                timer_i* timer = nullptr;
                auto now = monotonic_clock::now();
                {
                    std::unique_lock<std::mutex> lock(mutex_);
                    if (dead_) return;

                    auto it = abs_ordered_timers_.begin();
                    if (it == abs_ordered_timers_.end())
                    {
                        thread_cv_.wait(lock);
                    }
                    else if ((*it)->abs_ <= now)
                    {
                        timer = *it;
                        abs_ordered_timers_.erase(it);
                        timers_.erase(timer);
                    }
                    else
                    {
                        milliseconds dur = duration_cast<milliseconds>((*it)->abs_ - now);
                        thread_cv_.wait_for(lock, dur);
                    }
                }

                if (timer) timer->done();
            }
        }

    private:
        std::mutex mutex_;
        std::thread thread_;
        std::atomic<bool> dead_;
        std::condition_variable thread_cv_;
        std::set<timer_i*, _timer_comparer_t> timers_;
        std::multiset<timer_i*, _abs_comparer_t> abs_ordered_timers_;
};

timer_i::timer_sys_t* timer_i::sys_ = nullptr;

bool timer_i::init(void)
{
    sys_ = new (std::nothrow) timer_sys_t;
    return sys_ != nullptr;
}

void timer_i::fini(void)
{
    delete sys_;
    sys_ = nullptr;
}

timer_i::timer_i()
  : done_(true)
{
}

bool timer_i::start(const timer_i::millis_t& interval)
{
    return sys_->start(interval, *this);
}

void timer_i::stop()
{
    sys_->stop(*this);
}

bool timer_i::try_waiting()
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (done_)
    {
        done_ = false;
        return true;
    }
    return false;
}

void timer_i::done()
{
    on_time();
    std::lock_guard<std::mutex> lock(mutex_);
    done_ = true;
    cv_.notify_all();
}

void timer_i::wait_done()
{
    std::unique_lock<std::mutex> lock(mutex_);
    if (!done_) cv_.wait(lock);
}

void timer_i::cancel()
{
    std::lock_guard<std::mutex> lock(mutex_);
    done_ = true;
}

timer_i::~timer_i()
{
}
