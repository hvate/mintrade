/*
 * 2026 Hvate
 * All rights reserved.
 *
 * logger_t 实现 — 异步线程池与各路输出的创建、按文件或标准输出重设日志、颜色开关（NO_COLOR / PLOUTUS_LOG_COLOR）。
 */

#include "logger_t.h"
#include <unistd.h>
#include <spdlog/async.h>
#include <spdlog/sinks/basic_file_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>

using namespace ploutus::log;

namespace
{
    constexpr size_t kAsyncQueueSize = 8192;
    constexpr size_t kAsyncThreadCount = 1;

    bool is_stdout_tty()
    {
        return ::isatty(STDOUT_FILENO) != 0;
    }

    bool env_truthy(const char* value)
    {
        return value[0] == '1' || std::strcmp(value, "true") == 0 || std::strcmp(value, "yes") == 0;
    }

    bool env_falsy(const char* value)
    {
        return value[0] == '0' || std::strcmp(value, "false") == 0 || std::strcmp(value, "no") == 0;
    }

    spdlog::color_mode log_color_mode()
    {
        const char* no_color = std::getenv("NO_COLOR");
        if (no_color != nullptr && no_color[0] != '\0')
            return spdlog::color_mode::never;

        const char* ploutus_color = std::getenv("PLOUTUS_LOG_COLOR");
        if (ploutus_color != nullptr && ploutus_color[0] != '\0')
        {
            if (env_truthy(ploutus_color))
                return spdlog::color_mode::always;

            if (env_falsy(ploutus_color))
                return spdlog::color_mode::never;
        }

        if (is_stdout_tty())
            return spdlog::color_mode::automatic;
        return spdlog::color_mode::never;
    }

    void ensure_async_thread_pool()
    {
        static bool initialized = false;
        if (!initialized)
        {
            spdlog::init_thread_pool(kAsyncQueueSize, kAsyncThreadCount);
            spdlog::set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%l] [thread %t] [%s %!:%#] %v");
            initialized = true;
        }
    }

    std::shared_ptr<spdlog::logger> make_async_stdout_logger(const char* name)
    {
        return spdlog::create_async<spdlog::sinks::stdout_color_sink_mt>(name, log_color_mode());
    }

    std::shared_ptr<spdlog::logger> make_async_file_logger(const char* name, const std::string& file)
    {
        return spdlog::create_async<spdlog::sinks::basic_file_sink_mt>(name, file);
    }
} // namespace

logger_t logger_t::logger_;

logger_t::logger_t()
{
    ensure_async_thread_pool();
    console_ = make_async_stdout_logger("console");
    console_->set_level(spdlog::level::off);
    spd_ = make_async_stdout_logger("log");
}

void logger_t::reset(const std::string& file, level_t level)
{
    ensure_async_thread_pool();
    logger_.spd_.reset();
    spdlog::drop("log");
    if (file.size())
    {
        logger_.spd_ = make_async_file_logger("log", file);
        logger_.console_->set_level(spdlog::level::info);
    }
    else
    {
        logger_.spd_ = make_async_stdout_logger("log");
        logger_.console_->set_level(spdlog::level::off);
    }

    switch (level)
    {
        case level_t::VERB:
            logger_.spd_->set_level(spdlog::level::debug);
            break;

        case level_t::INFO:
            logger_.spd_->set_level(spdlog::level::info);
            break;

        case level_t::WARN:
            logger_.spd_->set_level(spdlog::level::warn);
            break;

        case level_t::ERRO:
            logger_.spd_->set_level(spdlog::level::err);
            break;

        case level_t::NONE:
            logger_.spd_->set_level(spdlog::level::off);
            break;

        default:
            break;
    }
}

void logger_t::print(const std::string& str, level_t level)
{
    switch (level)
    {
        case level_t::VERB:
            logger_t::debug_at(__FILE__, __LINE__, SPDLOG_FUNCTION, str);
            break;

        case level_t::INFO:
            logger_t::info_at(__FILE__, __LINE__, SPDLOG_FUNCTION, str);
            break;

        case level_t::WARN:
            logger_t::warn_at(__FILE__, __LINE__, SPDLOG_FUNCTION, str);
            break;

        case level_t::ERRO:
            logger_t::erro_at(__FILE__, __LINE__, SPDLOG_FUNCTION, str);
            break;

        case level_t::NONE:
            logger_.spd_->flush();
            break;

        default:
            break;
    }
}
