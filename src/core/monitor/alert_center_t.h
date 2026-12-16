/*
 * 2026 Hvate
 * All rights reserved.
 *
 * alert_center_t — 监控与告警：进程内各组件（柜台、Ts、行情主备、策略）把需要人处理的事件报到这里，
 * 由登记的 sink 送出去（默认写日志；可再加 JSONL 文件等）。
 *
 * 报告方（source → code）：
 *   - Ts（"ts:<账户>"，见 trade_server_t::set_alert_source）：td_disconnected / td_logged_in、trading_halted / trading_resumed、
 *     request_outcome_unknown、order_report_inconsistent / order_unresolved、margin_mismatch / headroom_shortfall、
 *     position_mismatch（恢复时各带 _cleared）、recovery_mismatch、journal_open_failed；
 *   - FTDC 行情（"md:<前置地址>"）：md_disconnected / md_reconnected、md_login_failed、md_resubscribe_failed；
 *   - 行情主备（"md_merger"）：md_source_silent / md_source_recovered、md_subscribe_rejected；
 *   - 策略（"strategy:<策略名>"）：strategy_queue_full、strategy_max_loss、strategy_unrealized_max_loss。
 * 同一 source + code 在节流窗口内只送一次，之后送出的那条带上被省掉的条数，行情抖动时不刷屏。
 *
 * 线程：raise 可在任意线程调用，sink 在调用线程上同步执行（告警是低频事件；sink 应只做写日志、追加文件这类短操作，
 * 不得回调报告方）。raise 持本类的锁调 sink，所以多个线程同时报告时 sink 看到的是串行的调用。
 */
#ifndef __PLOUTUS_MONITOR_ALERT_CENTER_T__
#define __PLOUTUS_MONITOR_ALERT_CENTER_T__

#include <map>
#include <deque>
#include <mutex>
#include <chrono>
#include <memory>
#include <string>
#include <vector>
#include <cstdio>
#include <cstdint>
#include <utility>

namespace ploutus
{
    namespace monitor
    {
        /* 告警级别。 */
        enum class severity_t : uint8_t
        {
            info,       // 状态恢复类通知（重新登录、恢复交易、源恢复）
            warning,    // 需要关注但系统还在正常处理（对账差异、行情切换、队列满）
            critical,   // 需要人马上处理（柜台断线、停止交易、持仓对不上）
        };

        const char* severity_name(severity_t severity) noexcept;

        /* 一条告警。 */
        struct alert_t
        {
            severity_t severity = severity_t::info;   // 级别
            std::string source;                       // 报告方："ts:<账户名>"、"md_merger"、"strategy:<策略名>"
            std::string code;                         // 机器可读的类别，见各报告方（td_disconnected、trading_halted…）
            std::string message;                      // 给人看的说明
            uint64_t time_ns = 0;                     // 本地墙钟时间（epoch 纳秒）
            uint32_t suppressed = 0;                  // 本条之前在节流窗口内被省掉的同类条数
        };

        /* 告警出口。 */
        class alert_sink_i
        {
            public:
                virtual ~alert_sink_i() = default;
                virtual void on_alert(const alert_t& alert) = 0;
        };

        /* 写进程日志：critical 用 PLOUTUS_LOGC（文件 + 控制台），warning 用 LOGW，info 用 LOGI。默认已登记。 */
        class log_alert_sink_t final : public alert_sink_i
        {
            public:
                void on_alert(const alert_t& alert) override;
        };

        /*
         * 每条告警追加一行 JSON 到文件（便于外部监控程序 tail）。每条写完 fflush，不 fsync。
         * 字段：time_ns、severity、source、code、message、suppressed。
         */
        class jsonl_alert_sink_t final : public alert_sink_i
        {
            public:
                /* 以追加方式打开 path；打不开时抛 std::runtime_error。 */
                explicit jsonl_alert_sink_t(const std::string& path);
                ~jsonl_alert_sink_t() override;
                jsonl_alert_sink_t(const jsonl_alert_sink_t&) = delete;
                jsonl_alert_sink_t& operator = (const jsonl_alert_sink_t&) = delete;

                void on_alert(const alert_t& alert) override;
                const std::string& path() const { return path_; }

                /* JSON 字符串转义（不含两端引号）。 */
                static std::string escape(const std::string& text);

            private:
                std::string path_;      // 文件路径
                std::FILE* file_;       // 追加打开的文件
        };

        class alert_center_t final
        {
            public:
                static constexpr std::size_t k_recent_capacity = 256;   // recent() 保留的最近告警条数

                /* 进程内唯一的告警中心；第一次调用时建好并登记日志 sink。 */
                static alert_center_t& instance();

                alert_center_t();
                alert_center_t(const alert_center_t&) = delete;
                alert_center_t& operator = (const alert_center_t&) = delete;

                void add_sink(std::shared_ptr<alert_sink_i> sink);
                void remove_sink(const std::shared_ptr<alert_sink_i>& sink);
                /* 去掉全部 sink（包括默认的日志 sink）。 */
                void clear_sinks();

                /* 同一 source + code 的节流窗口；0 表示不节流。默认 5 秒。 */
                void set_throttle(std::chrono::milliseconds window);

                /*
                 * 报一条告警。节流窗口内重复的只计数不送；送出的告警记进 recent()。
                 * @return 本条送出了返回 true，被节流返回 false
                 */
                bool raise(severity_t severity, std::string source, std::string code, std::string message);

                /* 最近送出的告警（最多 k_recent_capacity 条，旧的在前）。 */
                std::vector<alert_t> recent() const;
                /* 累计送出 / 被节流的条数。 */
                uint64_t raised() const;
                uint64_t throttled() const;
                /* 清掉节流状态、最近告警和计数（不动 sink）。测试用。 */
                void reset();

            private:
                struct throttle_t
                {
                    std::chrono::steady_clock::time_point last;   // 上次送出的时间
                    uint32_t suppressed = 0;                      // 上次送出后被省掉的条数
                };

                mutable std::mutex mutex_;                                    // 保护以下全部
                std::vector<std::shared_ptr<alert_sink_i>> sinks_;            // 登记的出口
                std::chrono::milliseconds throttle_{5000};                    // 节流窗口
                std::map<std::pair<std::string, std::string>, throttle_t> throttles_;   // (source, code) → 节流状态
                std::deque<alert_t> recent_;                                  // 最近送出的告警
                uint64_t raised_ = 0;                                         // 累计送出
                uint64_t throttled_ = 0;                                      // 累计被节流
        };

        /* alert_center_t::instance().raise 的简写。 */
        inline bool raise_alert(const severity_t severity, std::string source, std::string code, std::string message)
        {
            return alert_center_t::instance().raise(severity, std::move(source), std::move(code), std::move(message));
        }
    }
}

#endif
