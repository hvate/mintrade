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
                if (stopping_)
                {
                    return;
                }
                stopping_ = true;
                timers_.clear();
            }
            cv_.notify_all();
            if (!worker_.joinable())
            {
                return;
            }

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
            {
                std::unique_lock<std::mutex> lock(mutex_);
                if (stopping_)
                {
                    return false;
                }
                mailbox_.push_back(std::move(job));
            }
            cv_.notify_all();
            return true;
        }

        void actor_t::schedule(const std::string& name, const clock_t::time_point when, job_t job)
        {
            {
                std::unique_lock<std::mutex> lock(mutex_);
                if (stopping_)
                {
                    return;
                }
                timers_[name] = timer_t{ when, std::move(job) };
            }
            cv_.notify_all();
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
            if (on_worker())
            {
                throw std::logic_error(tag_ + " wait_idle must not be called from the worker thread");
            }

            std::unique_lock<std::mutex> lock(mutex_);
            cv_.wait(lock, [this] { return stopping_ || (mailbox_.empty() && active_jobs_ == 0); });
        }

        bool actor_t::on_worker() const
        {
            return worker_.get_id() == std::this_thread::get_id();
        }

        bool actor_t::next_job(std::unique_lock<std::mutex>& lock, job_t& job)
        {
            for (;;)
            {
                if (!timers_.empty())
                {
                    const auto due = std::min_element(timers_.begin(), timers_.end(),
                        [](const auto& a, const auto& b) { return a.second.when < b.second.when; });
                    if (due->second.when <= clock_t::now())
                    {
                        job = std::move(due->second.job);
                        timers_.erase(due);
                        return true;
                    }
                }

                if (!mailbox_.empty())
                {
                    job = std::move(mailbox_.front());
                    mailbox_.pop_front();
                    return true;
                }

                if (stopping_)
                {
                    return false;
                }

                if (timers_.empty())
                {
                    cv_.wait(lock);
                }
                else
                {
                    const auto earliest = std::min_element(timers_.begin(), timers_.end(),
                        [](const auto& a, const auto& b) { return a.second.when < b.second.when; });
                    cv_.wait_until(lock, earliest->second.when);
                }
            }
        }

        void actor_t::run()
        {
            for (;;)
            {
                job_t job;
                {
                    std::unique_lock<std::mutex> lock(mutex_);
                    if (!next_job(lock, job))
                    {
                        return;
                    }
                    ++active_jobs_;
                }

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

                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    --active_jobs_;
                }
                cv_.notify_all();
            }
        }
    } // namespace runtime
} // namespace ploutus
