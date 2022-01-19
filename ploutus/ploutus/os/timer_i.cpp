/*
 * Copyrights (c) 2014 Zhenyu Wu
 * All rights reserved.
 */
#include "timer_i.h"
#include <boost/intrusive/set.hpp>
#include <new>
#include <thread>
#include <atomic>

using namespace ploutus::os;
using boost::intrusive::compare;
using boost::intrusive::set;
using boost::intrusive::multiset;
using boost::intrusive::set_base_hook;
using boost::intrusive::base_hook;
using boost::intrusive::tag;
using std::chrono::milliseconds;
#ifdef __GNUC__
typedef std::chrono::steady_clock monotonic_clock;
#else
using std::chrono::monotonic_clock;
#endif
using std::chrono::duration_cast;
using std::mutex;
using std::unique_lock;
using std::lock_guard;
using std::thread;
using std::condition_variable;
using std::atomic;

class timer_i::timer_sys_t
{
private:
    struct _abs_comparer_t
    {
        bool operator()(const timer_i & t1, const timer_i & t2) const
        {
            return t1.abs_ < t2.abs_;
        }
    };
    struct _timer_comparer_t
    {
        bool operator()(const timer_i & t1, const timer_i & t2) const
        {
            return &t1 < &t2;
        }
    };
public:
    timer_sys_t()
        : dead_(false),
        thread_(&timer_sys_t::do_thread, this)
    {
    }
    bool start(const milliseconds & interval, timer_i & t)
    {
        unique_lock<mutex> lock(mutex_);
        if (!t.try_waiting())
        {
            return false;
        }
        t.abs_ = monotonic_clock::now() + interval;
        abs_ordered_timers_.insert(t);
        timers_.insert(t);
        thread_cv_.notify_one();
        return true;
    }
    void stop(timer_i & t)
    {
        unique_lock<mutex> lock(mutex_);
        auto it = timers_.find(t);
        if (it != timers_.end())
        {
            auto ptr = &(*it);
            timers_.erase(it);
            abs_ordered_timers_.erase(abs_ordered_timers_.iterator_to(*ptr));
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
            unique_lock<mutex> lock(mutex_);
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
            timer_i * timer = nullptr;
            auto now = monotonic_clock::now();
            {
                unique_lock<mutex> lock(mutex_);
                if (dead_)
                {
                    return;
                }
                auto it = abs_ordered_timers_.begin();
                if (it == abs_ordered_timers_.end())
                {
                    thread_cv_.wait(lock);
                }
                else if ((*it).abs_ <= now)
                {
                    timer = &(*it);
                    abs_ordered_timers_.erase(it);
                    timers_.erase(timers_.iterator_to(*timer));
                }
                else
                {
                    milliseconds dur = duration_cast<milliseconds>((*it).abs_ - now);
                    thread_cv_.wait_for(lock, dur);
                }
            }
            if (timer)
            {
                timer->done();
            }
        }
    }
private:
    set <
        timer_i,
        base_hook<set_base_hook<tag<timer_tag>>>,
        compare<_timer_comparer_t>> timers_;
    multiset<
        timer_i,
        base_hook<set_base_hook<tag<timer_abs_tag>>>,
        compare<_abs_comparer_t>> abs_ordered_timers_;
    mutex mutex_;
    atomic<bool> dead_;
    condition_variable thread_cv_;
    thread thread_;
};

timer_i::timer_sys_t * timer_i::_sys = nullptr;

bool timer_i::init(void)
{
    _sys = new (std::nothrow) timer_sys_t;
    return _sys != nullptr;
}
void timer_i::fini(void)
{
    delete _sys;
    _sys = nullptr;
}
timer_i::timer_i()
    : done_(true)
{
}
bool timer_i::start(const timer_i::millis_t & interval)
{
    return _sys->start(interval, *this);
}
void timer_i::stop()
{
    _sys->stop(*this);
}
bool timer_i::try_waiting()
{
    lock_guard<mutex> lock(mutex_);
    if (done_)
    {
        done_ = false;
        return true;
    }
    return false;
}
void timer_i::done()
{
    ontime();
    lock_guard<mutex> lock(mutex_);
    done_ = true;
    cv_.notify_all();
}
void timer_i::wait_done()
{
    unique_lock<mutex> lock(mutex_);
    if (!done_)
    {
        cv_.wait(lock);
    }
}
void timer_i::cancel()
{
    lock_guard<mutex> lock(mutex_);
    done_ = true;
}
timer_i::~timer_i()
{
}
