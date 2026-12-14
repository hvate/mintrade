/*
 * 2026 Hvate
 * All rights reserved.
 *
 * logger_t — 进程日志：基于 spdlog 的异步日志（写文件或标准输出）加一路控制台输出，PLOUTUS_LOG* 宏带源码位置；枚举可直接按底层整数格式化。
 */
#ifndef __PLOUTUS_LOG_LOGGER_T__
#define __PLOUTUS_LOG_LOGGER_T__

#include <memory>
#include <exception>
#include <type_traits>
#include <spdlog/spdlog.h>
#include <spdlog/fmt/std.h>

template <typename T>
struct fmt::formatter<T, char, std::enable_if_t<std::is_enum_v<T>, void>>
    : fmt::formatter<std::underlying_type_t<T>, char> 
{
    template <typename FormatContext>
    auto format(T val, FormatContext& ctx) const
    {
        return fmt::formatter<std::underlying_type_t<T>, char>::format(
        static_cast<std::underlying_type_t<T>>(val), ctx);
    }
};

namespace ploutus
{
    namespace log
    {
        class logger_t
        {
            private:
                static logger_t logger_;
                std::shared_ptr<spdlog::logger> spd_;
                std::shared_ptr<spdlog::logger> console_;

            public:
                enum class level_t
                {
                    VERB,
                    INFO,
                    WARN,
                    ERRO,
                    NONE
                };

            private:
                logger_t();

            public:
                static void reset(const std::string& file, level_t level);
                static void print(const std::string& str, level_t level);

                template <typename... Ts>
                static void debug_impl(spdlog::source_loc loc, const Ts & ... paras)
                {
                    logger_.spd_->log(loc, spdlog::level::debug, paras...);
                }

                template <typename... Ts>
                static void info_impl(spdlog::source_loc loc, const Ts & ... paras)
                {
                    logger_.spd_->log(loc, spdlog::level::info, paras...);
                }

                template <typename... Ts>
                static void warn_impl(spdlog::source_loc loc, const Ts & ... paras)
                {
                    logger_.spd_->log(loc, spdlog::level::warn, paras...);
                }

                template <typename... Ts>
                static void erro_impl(spdlog::source_loc loc, const Ts & ... paras)
                {
                    logger_.spd_->log(loc, spdlog::level::err, paras...);
                }

                template <typename... Ts>
                static void console_impl(spdlog::source_loc loc, const Ts & ... paras)
                {
                    info_impl(loc, paras...);
                    logger_.console_->log(loc, spdlog::level::warn, paras...);
                }

                template <typename... Ts>
                static void debug_at(const char* file, int line, const char* func, const Ts & ... paras)
                {
                    debug_impl(spdlog::source_loc{file, line, func}, paras...);
                }

                template <typename... Ts>
                static void info_at(const char* file, int line, const char* func, const Ts & ... paras)
                {
                    info_impl(spdlog::source_loc{file, line, func}, paras...);
                }

                template <typename... Ts>
                static void warn_at(const char* file, int line, const char* func, const Ts & ... paras)
                {
                    warn_impl(spdlog::source_loc{file, line, func}, paras...);
                }

                template <typename... Ts>
                static void erro_at(const char* file, int line, const char* func, const Ts & ... paras)
                {
                    erro_impl(spdlog::source_loc{file, line, func}, paras...);
                }

                template <typename... Ts>
                static void console_at(const char* file, int line, const char* func, const Ts & ... paras)
                {
                    console_impl(spdlog::source_loc{file, line, func}, paras...);
                }
        };
    }
}

#ifndef PLOUTUS_LOG_NO_SOURCE_LOC
#define PLOUTUS_LOGD(...) ::ploutus::log::logger_t::debug_at(__FILE__, __LINE__, SPDLOG_FUNCTION, __VA_ARGS__)
#define PLOUTUS_LOGI(...) ::ploutus::log::logger_t::info_at(__FILE__, __LINE__, SPDLOG_FUNCTION, __VA_ARGS__)
#define PLOUTUS_LOGW(...) ::ploutus::log::logger_t::warn_at(__FILE__, __LINE__, SPDLOG_FUNCTION, __VA_ARGS__)
#define PLOUTUS_LOGE(...) ::ploutus::log::logger_t::erro_at(__FILE__, __LINE__, SPDLOG_FUNCTION, __VA_ARGS__)
#define PLOUTUS_LOGC(...) ::ploutus::log::logger_t::console_at(__FILE__, __LINE__, SPDLOG_FUNCTION, __VA_ARGS__)
/* 走不到的分支：Release 下也生效，先记错误日志再终止进程（代替 default 分支里的 assert(false)）。 */
#define PLOUTUS_UNREACHABLE(...) \
    do { \
        PLOUTUS_LOGE(__VA_ARGS__); \
        std::terminate(); \
    } while (0)
#endif

#endif
