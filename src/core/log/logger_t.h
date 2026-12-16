/*
 * 2026 Hvate
 * All rights reserved.
 *
 * logger_t — 进程日志：基于 spdlog 的异步日志（写文件或标准输出）加一路控制台输出，PLOUTUS_LOG* 宏带源码位置；枚举可直接按底层整数格式化。
 * PLOUTUS_LOGD / I / W / E 先判断级别再求参数：关掉的级别不会去算参数（如 nano_to_string），所以参数里不要写有副作用的表达式。
 */
#ifndef __PLOUTUS_LOG_LOGGER_T__
#define __PLOUTUS_LOG_LOGGER_T__

#include <memory>
#include <string>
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

                /* 该级别当前是否输出：一次原子读加比较，PLOUTUS_LOG* 宏用它决定要不要求参数 */
                static bool enabled(const spdlog::level::level_enum level)
                {
                    return logger_.spd_->should_log(level);
                }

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

        /* 日志标签：实例名为空时是 "[module]"，否则 "[module:instance]"（如 "[trade_server:account_a]"）。 */
        inline std::string instance_tag(const char* module, const std::string& instance)
        {
            return instance.empty() ? "[" + std::string(module) + "]" : "[" + std::string(module) + ":" + instance + "]";
        }
    }
}

#ifndef PLOUTUS_LOG_NO_SOURCE_LOC
/* 级别开着才求参数并输出；展开成 void 表达式，单独成句、放进 if / 三目都和原来一样用 */
#define PLOUTUS_LOG_IF_ENABLED_(level, func, ...) \
    (::ploutus::log::logger_t::enabled(level) \
        ? ::ploutus::log::logger_t::func(__FILE__, __LINE__, SPDLOG_FUNCTION, __VA_ARGS__) : static_cast<void>(0))
#define PLOUTUS_LOGD(...) PLOUTUS_LOG_IF_ENABLED_(::spdlog::level::debug, debug_at, __VA_ARGS__)
#define PLOUTUS_LOGI(...) PLOUTUS_LOG_IF_ENABLED_(::spdlog::level::info, info_at, __VA_ARGS__)
#define PLOUTUS_LOGW(...) PLOUTUS_LOG_IF_ENABLED_(::spdlog::level::warn, warn_at, __VA_ARGS__)
#define PLOUTUS_LOGE(...) PLOUTUS_LOG_IF_ENABLED_(::spdlog::level::err, erro_at, __VA_ARGS__)
/* 控制台提示另走一路 console 输出，不按文件日志的级别跳过 */
#define PLOUTUS_LOGC(...) ::ploutus::log::logger_t::console_at(__FILE__, __LINE__, SPDLOG_FUNCTION, __VA_ARGS__)
/* 走不到的分支：Release 下也生效，先记错误日志再终止进程（代替 default 分支里的 assert(false)）。 */
#define PLOUTUS_UNREACHABLE(...) \
    do { \
        PLOUTUS_LOGE(__VA_ARGS__); \
        std::terminate(); \
    } while (0)
#endif

#endif
