/*
 * 2026 Hvate
 * All rights reserved.
 *
 * actor_t.h — 单工作线程执行器：mailbox 串行执行任务，外加按名字登记的定时任务。
 * 宿主（如 Ts、FAST 模式）的状态只在工作线程上改，所以不需要业务锁；外部线程只投递任务。
 *
 * mailbox 是两个 vector 双缓冲：投递方持锁 push_back，工作线程一次加锁把整批换出来、放锁后逐个执行，
 * 容量留着下一轮用，稳态下队列本身不分配内存。投递只在工作线程睡着时唤醒它（notify_one），忙时不发 futex。
 * 顺序：按投递时取到锁的先后（全局 FIFO，同一线程投递的保持先后）；到期的定时任务排在这一批 mailbox 任务前面。
 */
#ifndef __PLOUTUS_RUNTIME_ACTOR_T__
#define __PLOUTUS_RUNTIME_ACTOR_T__

#include <map>
#include <mutex>
#include <vector>
#include <chrono>
#include <future>
#include <memory>
#include <string>
#include <thread>
#include <stdexcept>
#include <functional>
#include <condition_variable>

namespace ploutus
{
    namespace runtime
    {
        class actor_t final
        {
            public:
                using job_t = std::function<void()>;
                using clock_t = std::chrono::steady_clock;

                /* log_tag 用于工作线程里任务抛异常时的日志 */
                explicit actor_t(std::string log_tag);
                ~actor_t();

                actor_t(const actor_t&) = delete;
                actor_t& operator = (const actor_t&) = delete;

                /*
                 * 启动工作线程。owner 由工作线程持有到线程退出：宿主对象至少活到最后一个任务执行完，
                 * 即使最后一个外部句柄在任务里被释放。
                 */
                void start(std::shared_ptr<void> owner);

                /*
                 * 不再接受新任务和定时任务；已入队的任务执行完后线程退出。
                 * 在工作线程上调用时把线程分离，否则等线程退出。
                 */
                void stop();

                /* 投递任务；已关停时返回 false */
                bool post(job_t job);

                /*
                 * 定时任务：到 when 时在工作线程执行一次。同名的再登记一次就覆盖上一次。
                 * 到期的定时任务先于 mailbox 里的任务执行；关停后不再执行。可在任意线程调用。
                 */
                void schedule(const std::string& name, clock_t::time_point when, job_t job);
                void cancel(const std::string& name);
                bool scheduled(const std::string& name) const;

                /* 阻塞到 mailbox 清空且没有任务在执行（不等还没到期的定时任务）；在工作线程上调用抛 std::logic_error */
                void wait_idle();

                bool on_worker() const;

                /*
                 * 在工作线程上执行 fn 并返回其结果：已在工作线程时直接执行，否则投递后阻塞等待。
                 * 已关停时抛 std::runtime_error。
                 */
                template <typename F>
                auto call(F fn) -> decltype(fn())
                {
                    if (on_worker()) return fn();

                    auto promise = std::make_shared<std::promise<decltype(fn())>>();
                    auto result = promise->get_future();
                    if (!post([promise, fn] { promise->set_value(fn()); })) throw std::runtime_error(tag_ + " is stopping");
                    return result.get();
                }

            private:
                struct timer_t
                {
                    clock_t::time_point when;
                    job_t job;
                };

                void run();
                /* 持锁调用：把到期的定时任务和 mailbox 里的任务取进 batch（batch 须为空），没有就等；关停且 mailbox 已空时返回 false */
                bool next_batch(std::unique_lock<std::mutex>& lock, std::vector<job_t>& batch);
                /* 执行一个任务，异常记 ERROR 不外抛 */
                void run_job(job_t& job) noexcept;

                const std::string tag_;
                std::vector<job_t> mailbox_;                    // 待执行的任务（与工作线程的批交替使用）
                std::map<std::string, timer_t> timers_;         // 名字 → 定时任务
                mutable std::mutex mutex_;                      // 保护以下状态和 mailbox_ / timers_
                std::condition_variable work_cv_;               // 工作线程等任务 / 定时任务到期
                std::condition_variable idle_cv_;               // wait_idle 等 mailbox 清空
                bool stopping_ = false;                         // 已关停
                bool worker_waiting_ = false;                   // 工作线程在 work_cv_ 上睡着
                bool busy_ = false;                             // 工作线程在执行一批任务
                std::size_t idle_waiters_ = 0;                  // 在 wait_idle 里等的线程数
                std::thread worker_;
        };
    } // namespace runtime
} // namespace ploutus

#endif
