/*
 * 2026 Hvate
 * All rights reserved.
 *
 * actor_t.cpp — 单工作线程执行器实现。
 */

#include "actor_t.h"

#include "ploutus/log/logger_t.h"

#include <algorithm>

namespace ploutus
{
    namespace runtime
    {
        actor_t::actor_t(std::string log_tag)
          : tag_(std::move(log_tag))
        {
        }

        actor_t::~actor_t()
        {
            stop();
        }

        void actor_t::start(std::shared_ptr<void> owner)
        {
            worker_ = std::thread([this, owner = std::move(owner)] { run(); });
        }

        void actor_t::stop()
        {
            {
                std::unique_lock<std::mutex> lock(mutex_);
                if (stopping_) return;

                stopping_ = true;
                timers_.clear();
            }
            work_cv_.notify_all();
            idle_cv_.notify_all();

            if (!worker_.joinable()) return;

            if (on_worker())
            {
                worker_.detach();
            }
            else
            {
                worker_.join();
            }
        }

        bool actor_t::post(job_t job)
        {
            bool wake = false;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                if (stopping_) return false;

                mailbox_.push_back(std::move(job));
                wake = worker_waiting_;
            }
            // 工作线程忙时它会自己回来取，不用唤醒
            if (wake) work_cv_.notify_one();
            return true;
        }

        void actor_t::schedule(const std::string& name, const clock_t::time_point when, job_t job)
        {
            bool wake = false;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                if (stopping_) return;

                timers_[name] = timer_t{ when, std::move(job) };
                wake = worker_waiting_;
            }
            // 睡着的工作线程按旧的最早到期时间定了闹钟，叫醒它重新算
            if (wake) work_cv_.notify_one();
        }

        void actor_t::cancel(const std::string& name)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            timers_.erase(name);
        }

        bool actor_t::scheduled(const std::string& name) const
        {
            std::unique_lock<std::mutex> lock(mutex_);
            return timers_.count(name) != 0;
        }

        void actor_t::wait_idle()
        {
            if (on_worker()) throw std::logic_error(tag_ + " wait_idle must not be called from the worker thread");

            std::unique_lock<std::mutex> lock(mutex_);
            ++idle_waiters_;
            idle_cv_.wait(lock, [this] { return stopping_ || (mailbox_.empty() && !busy_); });
            --idle_waiters_;
        }

        bool actor_t::on_worker() const
        {
            return worker_.get_id() == std::this_thread::get_id();
        }

        bool actor_t::next_batch(std::unique_lock<std::mutex>& lock, std::vector<job_t>& batch)
        {
            for (;;)
            {
                // 到期的定时任务按到期先后排在最前（定时任务只有几个，线性找）
                clock_t::time_point earliest = clock_t::time_point::max();
                if (!timers_.empty())
                {
                    const auto now = clock_t::now();
                    for (;;)
                    {
                        auto due = timers_.end();
                        for (auto it = timers_.begin(); it != timers_.end(); ++it)
                        {
                            if (it->second.when <= now && (due == timers_.end() || it->second.when < due->second.when)) due = it;
                        }

                        if (due == timers_.end()) break;

                        batch.push_back(std::move(due->second.job));
                        timers_.erase(due);
                    }

                    for (const auto& entry : timers_)
                    {
                        earliest = std::min(earliest, entry.second.when);
                    }
                }

                if (!mailbox_.empty())
                {
                    if (batch.empty())
                    {
                        // 常见情况：整批换出，两个 vector 的容量都留着
                        batch.swap(mailbox_);
                    }
                    else
                    {
                        for (auto& job : mailbox_)
                        {
                            batch.push_back(std::move(job));
                        }
                        mailbox_.clear();
                    }
                }

                if (!batch.empty()) return true;

                if (stopping_) return false;

                worker_waiting_ = true;
                if (earliest == clock_t::time_point::max())
                {
                    work_cv_.wait(lock);
                }
                else
                {
                    work_cv_.wait_until(lock, earliest);
                }
                worker_waiting_ = false;
            }
        }

        void actor_t::run_job(job_t& job) noexcept
        {
            try
            {
                job();
            }
            catch (const std::exception& error)
            {
                PLOUTUS_LOGE("{} exception in worker command error={}", tag_, error.what());
            }
            catch (...)
            {
                PLOUTUS_LOGE("{} unknown exception in worker command", tag_);
            }

            try
            {
                // 跑完就放掉捕获的对象（和逐个取任务时一样早），不等整批结束
                job = nullptr;
            }
            catch (...)
            {
                PLOUTUS_LOGE("{} exception while releasing a worker command", tag_);
            }
        }

        void actor_t::run()
        {
            std::vector<job_t> batch;
            for (;;)
            {
                {
                    std::unique_lock<std::mutex> lock(mutex_);
                    busy_ = false;
                    if (idle_waiters_ != 0 && mailbox_.empty()) idle_cv_.notify_all();

                    if (!next_batch(lock, batch)) return;

                    busy_ = true;
                }

                for (auto& job : batch)
                {
                    run_job(job);
                }
                batch.clear();
            }
        }
    } // namespace runtime
} // namespace ploutus
