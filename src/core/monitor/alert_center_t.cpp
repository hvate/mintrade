/*
 * 2026 Hvate
 * All rights reserved.
 *
 * alert_center_t 实现：节流、最近告警环、日志 / JSONL 出口。
 */

#include "alert_center_t.h"
#include "ploutus/log/logger_t.h"

#include <cerrno>
#include <cstring>
#include <algorithm>
#include <stdexcept>

namespace ploutus
{
    namespace monitor
    {
        const char* severity_name(const severity_t severity) noexcept
        {
            switch (severity)
            {
                case severity_t::info:     return "info";
                case severity_t::warning:  return "warning";
                case severity_t::critical: return "critical";
            }
            return "unknown";
        }

        // ---- log_alert_sink_t ----

        void log_alert_sink_t::on_alert(const alert_t& alert)
        {
            switch (alert.severity)
            {
                case severity_t::info:
                    PLOUTUS_LOGI("[alert] INFO source={} code={} suppressed={} {}", alert.source, alert.code, alert.suppressed, alert.message);
                    return;

                case severity_t::warning:
                    PLOUTUS_LOGW("[alert] WARNING source={} code={} suppressed={} {}", alert.source, alert.code, alert.suppressed, alert.message);
                    return;

                case severity_t::critical:
                    PLOUTUS_LOGC("[alert] CRITICAL source={} code={} suppressed={} {}", alert.source, alert.code, alert.suppressed, alert.message);
                    return;
            }
        }

        // ---- jsonl_alert_sink_t ----

        jsonl_alert_sink_t::jsonl_alert_sink_t(const std::string& path)
          : path_(path),
            file_(std::fopen(path.c_str(), "a"))
        {
            if (!file_) throw std::runtime_error("cannot open alert file " + path + ": " + std::strerror(errno));
        }

        jsonl_alert_sink_t::~jsonl_alert_sink_t()
        {
            if (file_) std::fclose(file_);
        }

        std::string jsonl_alert_sink_t::escape(const std::string& text)
        {
            std::string out;
            out.reserve(text.size() + 8);
            for (const char c : text)
            {
                switch (c)
                {
                    case '"':  out += "\\\""; break;
                    case '\\': out += "\\\\"; break;
                    case '\n': out += "\\n";  break;
                    case '\r': out += "\\r";  break;
                    case '\t': out += "\\t";  break;

                    default:
                        if (static_cast<unsigned char>(c) < 0x20)
                        {
                            char buf[8];
                            std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(static_cast<unsigned char>(c)));
                            out += buf;
                        }
                        else
                        {
                            out += c;
                        }
                }
            }
            return out;
        }

        void jsonl_alert_sink_t::on_alert(const alert_t& alert)
        {
            const std::string line = "{\"time_ns\":" + std::to_string(alert.time_ns)
                + ",\"severity\":\"" + severity_name(alert.severity)
                + "\",\"source\":\"" + escape(alert.source)
                + "\",\"code\":\"" + escape(alert.code)
                + "\",\"message\":\"" + escape(alert.message)
                + "\",\"suppressed\":" + std::to_string(alert.suppressed) + "}\n";
            if (std::fwrite(line.data(), 1, line.size(), file_) != line.size() || std::fflush(file_) != 0)
            {
                PLOUTUS_LOGE("[alert] write to {} failed: {}", path_, std::strerror(errno));
            }
        }

        // ---- alert_center_t ----

        alert_center_t& alert_center_t::instance()
        {
            // 不析构：进程退出时其他静态对象的析构里可能还在报告
            static alert_center_t* center = []
            {
                auto created = new alert_center_t();
                created->add_sink(std::make_shared<log_alert_sink_t>());
                return created;
            }();
            return *center;
        }

        alert_center_t::alert_center_t() = default;

        void alert_center_t::add_sink(std::shared_ptr<alert_sink_i> sink)
        {
            if (!sink) return;

            std::lock_guard<std::mutex> lock(mutex_);
            sinks_.push_back(std::move(sink));
        }

        void alert_center_t::remove_sink(const std::shared_ptr<alert_sink_i>& sink)
        {
            std::lock_guard<std::mutex> lock(mutex_);
            sinks_.erase(std::remove(sinks_.begin(), sinks_.end(), sink), sinks_.end());
        }

        void alert_center_t::clear_sinks()
        {
            std::lock_guard<std::mutex> lock(mutex_);
            sinks_.clear();
        }

        void alert_center_t::set_throttle(const std::chrono::milliseconds window)
        {
            std::lock_guard<std::mutex> lock(mutex_);
            throttle_ = window;
        }

        bool alert_center_t::raise(const severity_t severity, std::string source, std::string code, std::string message)
        {
            const auto now = std::chrono::steady_clock::now();
            std::lock_guard<std::mutex> lock(mutex_);

            uint32_t suppressed = 0;
            if (throttle_.count() > 0)
            {
                auto inserted = throttles_.emplace(std::make_pair(source, code), throttle_t{});
                auto& state = inserted.first->second;
                if (!inserted.second && now - state.last < throttle_)
                {
                    ++state.suppressed;
                    ++throttled_;
                    return false;
                }

                suppressed = state.suppressed;
                state.last = now;
                state.suppressed = 0;
            }

            alert_t alert;
            alert.severity = severity;
            alert.source = std::move(source);
            alert.code = std::move(code);
            alert.message = std::move(message);
            alert.time_ns = uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::system_clock::now().time_since_epoch()).count());
            alert.suppressed = suppressed;
            ++raised_;

            for (const auto& sink : sinks_)
            {
                try
                {
                    sink->on_alert(alert);
                }
                catch (const std::exception& e)
                {
                    PLOUTUS_LOGE("[alert] sink threw: {} source={} code={}", e.what(), alert.source, alert.code);
                }
            }

            if (recent_.size() == k_recent_capacity) recent_.pop_front();

            recent_.push_back(std::move(alert));
            return true;
        }

        std::vector<alert_t> alert_center_t::recent() const
        {
            std::lock_guard<std::mutex> lock(mutex_);
            return std::vector<alert_t>(recent_.begin(), recent_.end());
        }

        uint64_t alert_center_t::raised() const
        {
            std::lock_guard<std::mutex> lock(mutex_);
            return raised_;
        }

        uint64_t alert_center_t::throttled() const
        {
            std::lock_guard<std::mutex> lock(mutex_);
            return throttled_;
        }

        void alert_center_t::reset()
        {
            std::lock_guard<std::mutex> lock(mutex_);
            throttles_.clear();
            recent_.clear();
            raised_ = 0;
            throttled_ = 0;
        }
    }
}
