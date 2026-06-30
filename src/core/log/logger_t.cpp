/*
 * 2026 Hvate
 * All rights reserved.
 */

#include "logger_t.h"

#ifdef _WIN32
#  include <io.h>
#else
#  include <unistd.h>
#endif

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
    #ifdef _WIN32
            return ::_isatty(_fileno(stdout)) != 0;
    #else
            return ::isatty(STDOUT_FILENO) != 0;
    #endif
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

logger_t logger_t::_logger;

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
    _logger.spd_.reset();
    spdlog::drop("log");
    if (file.size())
    {
        _logger.spd_ = make_async_file_logger("log", file);
        _logger.console_->set_level(spdlog::level::info);
    }
    else
    {
        _logger.spd_ = make_async_stdout_logger("log");
        _logger.console_->set_level(spdlog::level::off);
    }

    switch (level)
    {
        case level_t::VERB:
            _logger.spd_->set_level(spdlog::level::debug);
            break;
        case level_t::INFO:
            _logger.spd_->set_level(spdlog::level::info);
            break;
        case level_t::WARN:
            _logger.spd_->set_level(spdlog::level::warn);
            break;
        case level_t::ERRO:
            _logger.spd_->set_level(spdlog::level::err);
            break;
        case level_t::NONE:
            _logger.spd_->set_level(spdlog::level::off);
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
            _logger.spd_->flush();
            break;
        default:
            break;
    }
}
