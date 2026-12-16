/*
 * 2026 Hvate
 * All rights reserved.
 *
 * strategy_engine_t — 策略引擎：每个策略一个事件线程，行情 / 因子 / 回报按到达顺序在这一个线程上处理。
 *
 * 队列是 Disruptor（thirdparty/disruptor-cpp）的多生产者环形缓冲：格子启动时一次建好，生产者占格、原地填、发布，
 * 事件线程（BatchEventProcessor）成批取出处理，热路径上没有锁和内存分配。
 *
 * 生产者：
 *   - Ss（行情 / 因子线程）经 feed_port() 送 ACK_MKT / PUB_MKT / ACK_SIG / PUB_SIG / AKU_*；
 *   - Ts 工作线程经 report_port() 送 ORD_STS / TD_SESSION（即「策略回报队列」）；
 *   - 任意线程经 post() 送任务（如 Ts 认领旧单的回调）。
 * 入队时就把载荷拷进格子：PUB_MKT / PUB_SIG 拍下 Ss 共享行情和各因子的当前值，ORD_STS / TD_SESSION 拷一份 protobuf。
 * 所以事件线程处理的是事件到达那一刻的数据，晚处理不会读到更新的 tick，也不会漏 tick；Ts 投完就返回，不等策略。
 *
 * 队列满：生产者记 ERROR（第 1、2、4、8… 次），再让出 CPU 重试到事件线程腾出格子（不丢事件）；引擎已停时直接丢。
 * 事件线程自己往队列投（如在事件里退订、Ss 同步回 AKU）且队列已满时不能等自己，改为当场同步处理。
 *
 * 生命周期：create → （订阅、认领旧单，事件先排队）→ start 起线程 → stop 停线程（不再处理排队中的事件）。
 * 宿主（regression_t）在析构和 shutdown 里调 stop，所以 sink 指针在事件线程里一直有效。
 * 回测、单测、Python 不用本类：消息在调用方线程直接进 regression_t::recv（见 strategy_engine_config_t::threaded）。
 */
#ifndef __PLOUTUS_PRICER_STRATEGY_STRATEGY_ENGINE_T__
#define __PLOUTUS_PRICER_STRATEGY_STRATEGY_ENGINE_T__

#include "types/market_data_t.h"
#include "ploutus/protobuf/msg_t.h"
#include "ploutus/signal/signal_t.h"
#include "ploutus/interface/receptor_i.h"

#include <chrono>
#include <memory>
#include <string>
#include <cstdint>
#include <functional>

namespace ploutus
{
    namespace pricer
    {
        namespace strategy
        {
            /* 策略引擎配置。 */
            struct strategy_engine_config_t
            {
                /* 事件线程空闲时怎么等新事件。 */
                enum class wait_t
                {
                    blocking,    // 条件变量睡眠：不占 CPU，唤醒多十几到几十微秒
                    phased,      // 先自旋、再让出 CPU，一段时间没事件再睡：忙时延迟低，闲时不占核
                    yielding,    // 自旋后 sched_yield：延迟低，空闲也占满一个核
                    busy_spin,   // 纯自旋：延迟最低，必须配合绑核独占
                };

                bool threaded = false;          // false：不建引擎，消息在调用方线程直接处理（回测、单测、Python）
                std::size_t capacity = 4096;    // 环形缓冲格数，须是 2 的幂；每格约 1 KB（tick 快照 + 回报副本），4096 格约 4 MB
                wait_t wait = wait_t::blocking; // 见 wait_t
                int cpu = -1;                   // 事件线程绑的核；-1 不绑

                /* "blocking" / "phased" / "yielding" / "busy_spin"；空串按 blocking，其他值抛 std::invalid_argument。 */
                static wait_t wait_from_string(const std::string& text);
                static const char* wait_name(wait_t wait) noexcept;
            };

            /*
             * PUB_MKT / PUB_SIG 入队时拍下的数据。tick 为空表示入队时还没有绑定的行情（ACK_MKT 还没到或被拒）。
             * signals / values 一一对应，顺序与 ACK_SIG 被接受的顺序相同。
             */
            struct strategy_feed_frame_t
            {
                const ploutus::types::market_snapshot_t* tick = nullptr;    // 入队时的整条 tick
                const ploutus::signal::signal_t* const* signals = nullptr;  // 入队时已接受的因子
                const ploutus::signal::signal_snapshot_t* values = nullptr; // 与 signals 同序的因子值
                std::size_t count = 0;                                      // signals / values 的个数

                /* signal 在本帧里的值；hint 是调用方猜的下标（通常就是它在自己列表里的位置），不在本帧里返回 nullptr。 */
                const ploutus::signal::signal_snapshot_t* find(const ploutus::signal::signal_t* signal, std::size_t hint) const noexcept
                {
                    if (hint < count && signals[hint] == signal) return &values[hint];

                    for (std::size_t i = 0; i < count; ++i)
                    {
                        if (signals[i] == signal) return &values[i];
                    }
                    return nullptr;
                }
            };

            /* 引擎的投递目标，三个回调都只在事件线程上调用。 */
            class strategy_event_sink_i
            {
                public:
                    virtual ~strategy_event_sink_i() = default;

                    /* Ss 侧消息。ACK_* 的 buf 是 Ss 的持久缓冲；PUB_MKT / PUB_SIG 的数据在 frame 里，buf 为空。 */
                    virtual void on_feed_event(const ploutus::protobuf::msg_t& msg, const strategy_feed_frame_t& frame) = 0;
                    /* Ts 侧消息（ORD_STS / TD_SESSION），buf 指向引擎格子里的副本，回调返回前有效。 */
                    virtual void on_report_event(const ploutus::protobuf::msg_t& msg) = 0;
                    /* post 进来的任务。 */
                    virtual void on_job_event(const std::function<void()>& job) = 0;
            };

            class strategy_engine_t final
            {
                public:
                    using job_t = std::function<void()>;

                    /*
                     * 建引擎：环形缓冲按 config.capacity 一次分配好。sink 由调用方保证活到 stop() 返回。
                     * @param name 日志前缀与线程名（线程名截到 15 字节）
                     */
                    static std::shared_ptr<strategy_engine_t> create(const std::string& name, const strategy_engine_config_t& config, strategy_event_sink_i* sink);

                    /* 析构时 stop()。接收口可能还被 Ss / Ts 拿着，之后它们送来的消息直接丢。 */
                    ~strategy_engine_t();
                    strategy_engine_t(const strategy_engine_t&) = delete;
                    strategy_engine_t& operator = (const strategy_engine_t&) = delete;

                    /* Ss 用的接收口：subscribe_symbol / subscribe_signal / unsubscribe_* 传它。对象不变，可作退订时的身份。 */
                    const std::shared_ptr<ploutus::i::receptor_i>& feed_port() const noexcept { return feed_port_; }
                    /* Ts 用的接收口：PLC_ORD / ABT_ORD / claim_orders 传它，回报经它进策略回报队列。 */
                    const std::shared_ptr<ploutus::i::receptor_i>& report_port() const noexcept { return report_port_; }

                    /* 投递任务到事件线程；已停时丢弃并返回 false。 */
                    bool post(job_t job);
                    /* 投递函数：持有引擎内部状态（不持有 sink），引擎析构后调用只返回 false。给 order_handler_t 的认领回调用。 */
                    std::function<bool(job_t)> poster() const;

                    /* 起事件线程，之前排队的事件按顺序处理。只有第一次调用有效。 */
                    void start();
                    /*
                     * 停事件线程：之后不再处理任何事件（正在处理的那一个处理完），新事件直接丢。幂等。
                     * 在事件线程上调用时不等线程退出。
                     */
                    void stop();

                    /* 等入队的事件处理完（或已停）；超时返回 false。测试用，在事件线程上调用直接返回 false。 */
                    bool wait_idle(std::chrono::milliseconds timeout);

                    /* 当前在事件线程上。 */
                    bool on_loop() const noexcept;
                    bool started() const noexcept;
                    bool stopped() const noexcept;
                    const strategy_engine_config_t& config() const noexcept;

                    /* 已入队 / 已处理（含停后跳过）的事件数，及队列满导致生产者等待的次数。 */
                    uint64_t published() const noexcept;
                    uint64_t processed() const noexcept;
                    uint64_t full_waits() const noexcept;

                private:
                    class core_t;
                    class port_t;

                    explicit strategy_engine_t(std::shared_ptr<core_t> core);

                    // 接收口只持有 core_：Ss / Ts 留着接收口不会让本对象或 sink 活着，也不会形成循环引用
                    std::shared_ptr<core_t> core_;                                // 队列、事件线程、生产者侧状态
                    std::shared_ptr<ploutus::i::receptor_i> feed_port_;           // Ss 接收口
                    std::shared_ptr<ploutus::i::receptor_i> report_port_;         // Ts 接收口
            };
        }
    }
}

#endif
