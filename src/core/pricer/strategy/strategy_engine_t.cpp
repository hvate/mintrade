/*
 * 2026 Hvate
 * All rights reserved.
 *
 * strategy_engine_t 实现。
 *
 * 队列：Disruptor 多生产者 RingBuffer。生产者 tryNext 占格 → 原地填 → publish；事件线程用 SequenceBarrier 等到
 * 可读的最大序号，逐格 dispatch，整批处理完再推进自己的 Sequence（它是环形缓冲的 gating sequence，
 * 推进后生产者才能复用这些格子）。没用 BatchEventProcessor：它在 run() 开头 clearAlert，halt 若早于 run 就丢了，
 * 这里自己写的循环在 stop 先于线程起来时也能退出。
 *
 * 性能：生产者一次 CAS 占格 + 拷载荷（PUB_MKT 约 600 字节的 tick）+ publish（blocking 等待策略下只在事件线程睡着时
 * 才加锁唤醒）；事件线程每批一次 Sequence 写。格子里的 vector / protobuf 复用，稳定后不再分配。
 */

#include "strategy_engine_t.h"

#include "protobuf/order_t.pb.h"
#include "ploutus/log/logger_t.h"
#include "ploutus/monitor/alert_center_t.h"

#include "Disruptor/Sequence.h"
#include "Disruptor/RingBuffer.h"
#include "Disruptor/AlertException.h"
#include "Disruptor/ISequenceBarrier.h"
#include "Disruptor/BusySpinWaitStrategy.h"
#include "Disruptor/YieldingWaitStrategy.h"
#include "Disruptor/LiteBlockingWaitStrategy.h"
#include "Disruptor/PhasedBackoffWaitStrategy.h"
#include "Disruptor/InsufficientCapacityException.h"

#include <mutex>
#include <atomic>
#include <thread>
#include <vector>
#include <stdexcept>

#include <sched.h>
#include <pthread.h>

using ploutus::types::market_data_t;
using ploutus::types::market_snapshot_t;
using ploutus::signal::signal_t;
using ploutus::signal::signal_snapshot_t;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::td_session_t;
using ploutus::protobuf::order_result_t;

namespace ploutus
{
    namespace pricer
    {
        namespace strategy
        {
            namespace
            {
                // phased 等待：先自旋这么久，再 yield 这么久，之后睡眠等唤醒
                constexpr auto k_phased_spin = std::chrono::microseconds(50);
                constexpr auto k_phased_yield = std::chrono::microseconds(500);

                std::shared_ptr<Disruptor::IWaitStrategy> make_wait_strategy(const strategy_engine_config_t::wait_t wait)
                {
                    switch (wait)
                    {
                        case strategy_engine_config_t::wait_t::blocking:  return std::make_shared<Disruptor::LiteBlockingWaitStrategy>();
                        case strategy_engine_config_t::wait_t::phased:    return Disruptor::PhasedBackoffWaitStrategy::withLiteLock(k_phased_spin, k_phased_yield);
                        case strategy_engine_config_t::wait_t::yielding:  return std::make_shared<Disruptor::YieldingWaitStrategy>();
                        case strategy_engine_config_t::wait_t::busy_spin: return std::make_shared<Disruptor::BusySpinWaitStrategy>();
                    }
                    return std::make_shared<Disruptor::LiteBlockingWaitStrategy>();
                }

                bool is_power_of_two(const std::size_t n) noexcept
                {
                    return n != 0 && (n & (n - 1)) == 0;
                }
            }

            strategy_engine_config_t::wait_t strategy_engine_config_t::wait_from_string(const std::string& text)
            {
                if (text.empty() || text == "blocking") return wait_t::blocking;

                if (text == "phased") return wait_t::phased;

                if (text == "yielding") return wait_t::yielding;

                if (text == "busy_spin") return wait_t::busy_spin;

                throw std::invalid_argument("unknown strategy engine wait strategy '" + text + "' (blocking / phased / yielding / busy_spin)");
            }

            const char* strategy_engine_config_t::wait_name(const wait_t wait) noexcept
            {
                switch (wait)
                {
                    case wait_t::blocking:  return "blocking";
                    case wait_t::phased:    return "phased";
                    case wait_t::yielding:  return "yielding";
                    case wait_t::busy_spin: return "busy_spin";
                }
                return "unknown";
            }

            // ---------------------------------------------------------------------------------------------
            // core_t：队列、事件线程、生产者侧状态。接收口和事件线程各持有一份 shared_ptr。
            // ---------------------------------------------------------------------------------------------
            class strategy_engine_t::core_t final : public std::enable_shared_from_this<core_t>
            {
                public:
                    // 一格事件；格子在环形缓冲里原地复用
                    struct event_t
                    {
                        enum class kind_t : uint8_t { feed, report, job };

                        kind_t kind = kind_t::feed;
                        msg_t msg{ msg_t::PUB_MKT, nullptr };    // ACK_* 的 buf 原样保留；回报的 buf 指向下面的副本
                        bool has_tick = false;                   // tick 有效
                        market_snapshot_t tick;                  // PUB_MKT / PUB_SIG 入队时的行情
                        std::vector<const signal_t*> signals;    // PUB_SIG 入队时已接受的因子
                        std::vector<signal_snapshot_t> values;   // 与 signals 同序的因子值
                        order_result_t result;                   // ORD_STS 副本
                        td_session_t session;                    // TD_SESSION 副本
                        job_t job;                               // post 的任务；处理后清空
                    };

                    core_t(const std::string& name, const strategy_engine_config_t& config, strategy_event_sink_i* sink)
                      : tag_("[strategy_engine:" + name + "]"),
                        alert_source_("strategy:" + name),
                        thread_name_(("st:" + name).substr(0, 15)),
                        config_(config),
                        sink_(sink),
                        ring_(Disruptor::RingBuffer<event_t>::createMultiProducer([] { return event_t(); }, static_cast<int32_t>(config.capacity),
                            make_wait_strategy(config.wait))),
                        barrier_(ring_->newBarrier()),
                        consumed_(std::make_shared<Disruptor::Sequence>())
                    {
                        ring_->addGatingSequences({ consumed_ });
                    }

                    ~core_t()
                    {
                        // 正常情况下 stop 已等线程退出；最后一个引用在事件线程上释放时线程已在退出路上，分离即可
                        if (!thread_.joinable()) return;

                        if (on_loop())
                        {
                            thread_.detach();
                        }
                        else
                        {
                            stopped_.store(true);
                            barrier_->alert();
                            thread_.join();
                        }
                    }

                    // ---- 生产者 ----

                    void push_feed(const msg_t& msg)
                    {
                        // ACK 在生产者线程上就记下共享缓冲：紧跟着的 PUB 入队时要拍快照，不能等事件线程处理完 ACK
                        if (msg.type == msg_t::ACK_MKT)
                        {
                            auto md = static_cast<market_data_t*>(msg.buf);
                            if (md && md->is_accept) market_.store(md);
                        }
                        else if (msg.type == msg_t::ACK_SIG)
                        {
                            auto signal = static_cast<const signal_t*>(msg.buf);
                            if (signal && signal->is_accept)
                            {
                                std::lock_guard<std::mutex> lock(signals_mutex_);
                                signals_.push_back(signal);
                            }
                        }

                        const int64_t sequence = claim();
                        if (sequence == k_stopped) return;

                        if (sequence == k_reentrant_full)
                        {
                            event_t local;
                            fill_feed(local, msg);
                            dispatch(local);
                            return;
                        }

                        fill_feed((*ring_)[sequence], msg);
                        ring_->publish(sequence);
                    }

                    void push_report(const msg_t& msg)
                    {
                        if ((msg.type != msg_t::ORD_STS && msg.type != msg_t::TD_SESSION) || !msg.buf)
                        {
                            PLOUTUS_LOGE("{} report port got unexpected msg type {} (buf {})", tag_, int(msg.type), msg.buf ? "set" : "null");
                            return;
                        }

                        const int64_t sequence = claim();
                        if (sequence == k_stopped) return;

                        if (sequence == k_reentrant_full)
                        {
                            event_t local;
                            fill_report(local, msg);
                            dispatch(local);
                            return;
                        }

                        fill_report((*ring_)[sequence], msg);
                        ring_->publish(sequence);
                    }

                    bool post(job_t job)
                    {
                        const int64_t sequence = claim();
                        if (sequence == k_stopped) return false;

                        if (sequence == k_reentrant_full)
                        {
                            event_t local;
                            local.kind = event_t::kind_t::job;
                            local.job = std::move(job);
                            dispatch(local);
                            return true;
                        }

                        auto& event = (*ring_)[sequence];
                        event.kind = event_t::kind_t::job;
                        event.job = std::move(job);
                        ring_->publish(sequence);
                        return true;
                    }

                    // ---- 启停 ----

                    void start()
                    {
                        std::lock_guard<std::mutex> lock(thread_mutex_);
                        if (started_.exchange(true) || stopped_.load()) return;

                        thread_ = std::thread([self = shared_from_this()] { self->run(); });
                    }

                    void stop()
                    {
                        std::thread worker;
                        {
                            std::lock_guard<std::mutex> lock(thread_mutex_);
                            if (stopped_.exchange(true)) return;

                            // 事件线程在 waitFor 里看到 alert 就退出；线程还没起来时 alert 标记留着，起来后第一次 waitFor 就退出
                            barrier_->alert();
                            if (!thread_.joinable()) return;

                            if (on_loop())
                            {
                                thread_.detach();
                                return;
                            }
                            worker = std::move(thread_);
                        }
                        worker.join();
                    }

                    bool wait_idle(const std::chrono::milliseconds timeout)
                    {
                        if (on_loop()) return false;

                        const int64_t target = ring_->cursor();
                        const auto deadline = std::chrono::steady_clock::now() + timeout;
                        while (consumed_->value() < target)
                        {
                            if (stopped_.load()) return true;

                            if (std::chrono::steady_clock::now() >= deadline) return false;

                            std::this_thread::sleep_for(std::chrono::microseconds(200));
                        }
                        return true;
                    }

                    bool on_loop() const noexcept { return loop_id_.load() == std::this_thread::get_id(); }
                    bool started() const noexcept { return started_.load(); }
                    bool stopped() const noexcept { return stopped_.load(); }
                    const strategy_engine_config_t& config() const noexcept { return config_; }
                    uint64_t published() const { return uint64_t(ring_->cursor() + 1); }
                    uint64_t processed() const { return uint64_t(consumed_->value() + 1); }
                    uint64_t full_waits() const noexcept { return full_waits_.load(std::memory_order_relaxed); }

                private:
                    static constexpr int64_t k_stopped = -1;          // claim：引擎已停，事件丢弃
                    static constexpr int64_t k_reentrant_full = -2;   // claim：事件线程自己投且队列满，改为同步处理

                    // 占一格。队列满时普通生产者记一次 ERROR 后让出 CPU 重试，引擎停了就放弃；
                    // 事件线程自己不能等自己腾格子，返回 k_reentrant_full
                    int64_t claim()
                    {
                        bool waited = false;
                        for (;;)
                        {
                            if (stopped_.load(std::memory_order_acquire)) return k_stopped;

                            try
                            {
                                return ring_->tryNext();
                            }
                            catch (const Disruptor::InsufficientCapacityException&)
                            {
                            }

                            if (on_loop())
                            {
                                PLOUTUS_LOGW("{} queue full ({} slots) on the event thread, handled inline", tag_, config_.capacity);
                                return k_reentrant_full;
                            }

                            if (!waited)
                            {
                                // 第 1、2、4、8… 次才打日志：回放这类持续灌数据的场景不刷屏
                                waited = true;
                                const uint64_t count = full_waits_.fetch_add(1, std::memory_order_relaxed) + 1;
                                if ((count & (count - 1)) == 0)
                                {
                                    PLOUTUS_LOGE("{} queue full ({} slots), producer waits for the strategy thread (full_waits={})", tag_, config_.capacity, count);
                                    monitor::raise_alert(monitor::severity_t::warning, alert_source_, "strategy_queue_full", fmt::format("strategy event "
                                        "queue full, market data and reports wait for the strategy thread capacity={} full_waits={}", config_.capacity, count));
                                }
                            }
                            std::this_thread::yield();
                        }
                    }

                    void fill_feed(event_t& event, const msg_t& msg)
                    {
                        event.kind = event_t::kind_t::feed;
                        event.msg = msg;
                        event.has_tick = false;
                        event.signals.clear();
                        event.values.clear();
                        if (msg.type != msg_t::PUB_MKT && msg.type != msg_t::PUB_SIG) return;

                        // PUB 的载荷（若有）属于 Ss 的栈或缓冲，不带过线程；数据都在快照里
                        event.msg.buf = nullptr;
                        if (auto md = market_.load())
                        {
                            md->snapshot(event.tick);
                            event.has_tick = true;
                        }

                        if (msg.type != msg_t::PUB_SIG) return;

                        std::lock_guard<std::mutex> lock(signals_mutex_);
                        for (const auto* signal : signals_)
                        {
                            event.signals.push_back(signal);
                            event.values.push_back(signal->snapshot());
                        }
                    }

                    void fill_report(event_t& event, const msg_t& msg)
                    {
                        event.kind = event_t::kind_t::report;
                        event.msg.type = msg.type;
                        if (msg.type == msg_t::ORD_STS)
                        {
                            event.result.CopyFrom(*static_cast<const order_result_t*>(msg.buf));
                            event.msg.buf = &event.result;
                        }
                        else
                        {
                            event.session.CopyFrom(*static_cast<const td_session_t*>(msg.buf));
                            event.msg.buf = &event.session;
                        }
                    }

                    // 事件线程上处理一格。sink 抛的异常记日志后吞掉：一条坏消息不能让策略线程退出
                    void dispatch(event_t& event) noexcept
                    {
                        if (!stopped_.load(std::memory_order_relaxed))
                        {
                            try
                            {
                                switch (event.kind)
                                {
                                    case event_t::kind_t::report:
                                        sink_->on_report_event(event.msg);
                                        break;

                                    case event_t::kind_t::job:
                                        if (event.job) sink_->on_job_event(event.job);
                                        break;

                                    case event_t::kind_t::feed:
                                    {
                                        strategy_feed_frame_t frame;
                                        frame.tick = event.has_tick ? &event.tick : nullptr;
                                        frame.signals = event.signals.data();
                                        frame.values = event.values.data();
                                        frame.count = event.signals.size();
                                        sink_->on_feed_event(event.msg, frame);
                                        break;
                                    }
                                }
                            }
                            catch (const std::exception& e)
                            {
                                PLOUTUS_LOGE("{} event msg type {} threw: {}", tag_, int(event.msg.type), e.what());
                            }
                            catch (...)
                            {
                                PLOUTUS_LOGE("{} event msg type {} threw unknown exception", tag_, int(event.msg.type));
                            }
                        }

                        // 任务捕获的对象（如 Ts 认领结果）不留在格子里
                        if (event.kind == event_t::kind_t::job) event.job = nullptr;
                    }

                    void run()
                    {
                        loop_id_.store(std::this_thread::get_id());
                        pthread_setname_np(pthread_self(), thread_name_.c_str());
                        if (config_.cpu >= 0)
                        {
                            cpu_set_t cpus;
                            CPU_ZERO(&cpus);
                            if (config_.cpu < CPU_SETSIZE) CPU_SET(config_.cpu, &cpus);

                            const int rc = config_.cpu < CPU_SETSIZE ? pthread_setaffinity_np(pthread_self(), sizeof(cpus), &cpus) : EINVAL;
                            if (rc != 0) PLOUTUS_LOGW("{} pin to cpu {} failed rc={}, thread runs unpinned", tag_, config_.cpu, rc);
                        }

                        PLOUTUS_LOGI("{} event thread started capacity={} wait={} cpu={} queued={}", tag_, config_.capacity,
                            strategy_engine_config_t::wait_name(config_.wait), config_.cpu, ring_->cursor() + 1);

                        int64_t next = consumed_->value() + 1;
                        for (;;)
                        {
                            try
                            {
                                const int64_t available = barrier_->waitFor(next);
                                if (available < next) continue;   // 占了格还没 publish，再等

                                for (; next <= available; ++next)
                                {
                                    dispatch((*ring_)[next]);
                                }
                                consumed_->setValue(available);
                            }
                            catch (const Disruptor::AlertException&)
                            {
                                if (stopped_.load()) break;

                                barrier_->clearAlert();
                            }
                        }

                        PLOUTUS_LOGI("{} event thread exit published={} processed={} full_waits={}", tag_, published(), processed(), full_waits());
                    }

                private:
                    const std::string tag_;                                       // 日志前缀
                    const std::string alert_source_;                              // 告警来源 strategy:<策略名>
                    const std::string thread_name_;                               // 事件线程名（≤15 字节）
                    const strategy_engine_config_t config_;                       // 构造时的配置
                    strategy_event_sink_i* const sink_;                           // 投递目标；stop 返回前有效

                    std::shared_ptr<Disruptor::RingBuffer<event_t>> ring_;        // 预分配的事件格
                    std::shared_ptr<Disruptor::ISequenceBarrier> barrier_;        // 事件线程在它上面等可读序号；stop 时 alert
                    std::shared_ptr<Disruptor::Sequence> consumed_;               // 已处理到的序号；gating sequence

                    // 生产者侧跟踪的 Ss 共享缓冲（入队拍快照用）
                    std::atomic<market_data_t*> market_{nullptr};                 // ACK_MKT 接受的共享行情
                    std::mutex signals_mutex_;                                    // 保护 signals_（ACK_SIG 写、PUB_SIG 读）
                    std::vector<const signal_t*> signals_;                        // ACK_SIG 接受的因子，按接受顺序

                    std::atomic<bool> started_{false};                            // start 已调用
                    std::atomic<bool> stopped_{false};                            // stop 已调用
                    std::atomic<std::thread::id> loop_id_{};                      // 事件线程 id
                    std::atomic<uint64_t> full_waits_{0};                         // 队列满时生产者等待的次数
                    std::mutex thread_mutex_;                                     // 保护 thread_ 的启停
                    std::thread thread_;                                          // 事件线程
            };

            // ---------------------------------------------------------------------------------------------
            // 接收口：Ss / Ts 拿着它；只持有 core_t，不持有引擎外壳和 sink
            // ---------------------------------------------------------------------------------------------
            class strategy_engine_t::port_t final : public ploutus::i::receptor_i
            {
                public:
                    enum class side_t { feed, report };

                    port_t(std::shared_ptr<core_t> core, const side_t side)
                      : core_(std::move(core)), side_(side)
                    {
                    }

                    void recv(const msg_t& msg) override
                    {
                        if (side_ == side_t::feed)
                        {
                            core_->push_feed(msg);
                        }
                        else
                        {
                            core_->push_report(msg);
                        }
                    }

                private:
                    const std::shared_ptr<core_t> core_;   // 队列与事件线程
                    const side_t side_;                    // 收哪一侧的消息
            };

            // ---------------------------------------------------------------------------------------------

            std::shared_ptr<strategy_engine_t> strategy_engine_t::create(const std::string& name, const strategy_engine_config_t& config,
                strategy_event_sink_i* sink)
            {
                if (!sink) throw std::invalid_argument("strategy_engine_t: sink is null");

                if (!is_power_of_two(config.capacity) || config.capacity > (std::size_t(1) << 24))
                {
                    throw std::invalid_argument("strategy_engine_t: capacity " + std::to_string(config.capacity) + " must be a power of 2 and at most 2^24");
                }

                auto core = std::make_shared<core_t>(name, config, sink);
                return std::shared_ptr<strategy_engine_t>(new strategy_engine_t(std::move(core)));
            }

            strategy_engine_t::strategy_engine_t(std::shared_ptr<core_t> core)
              : core_(std::move(core)),
                feed_port_(std::make_shared<port_t>(core_, port_t::side_t::feed)),
                report_port_(std::make_shared<port_t>(core_, port_t::side_t::report))
            {
            }

            strategy_engine_t::~strategy_engine_t()
            {
                core_->stop();
            }

            bool strategy_engine_t::post(job_t job)
            {
                return core_->post(std::move(job));
            }

            std::function<bool(strategy_engine_t::job_t)> strategy_engine_t::poster() const
            {
                return [core = core_](job_t job) { return core->post(std::move(job)); };
            }

            void strategy_engine_t::start()
            {
                core_->start();
            }

            void strategy_engine_t::stop()
            {
                core_->stop();
            }

            bool strategy_engine_t::wait_idle(const std::chrono::milliseconds timeout)
            {
                return core_->wait_idle(timeout);
            }

            bool strategy_engine_t::on_loop() const noexcept { return core_->on_loop(); }
            bool strategy_engine_t::started() const noexcept { return core_->started(); }
            bool strategy_engine_t::stopped() const noexcept { return core_->stopped(); }
            const strategy_engine_config_t& strategy_engine_t::config() const noexcept { return core_->config(); }
            uint64_t strategy_engine_t::published() const noexcept { return core_->published(); }
            uint64_t strategy_engine_t::processed() const noexcept { return core_->processed(); }
            uint64_t strategy_engine_t::full_waits() const noexcept { return core_->full_waits(); }
        }
    }
}
