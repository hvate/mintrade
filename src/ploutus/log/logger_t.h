/*
 * Copyright 2014 YanYun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Zyan Wu
 */

#ifndef __PLOUTUS_LOG_LOGGER_T__
#define __PLOUTUS_LOG_LOGGER_T__

#include <memory>
#include <spdlog/spdlog.h>

namespace ploutus
{
    namespace log
    {
        class logger_t
        {
        private:
            std::shared_ptr<spdlog::logger> spd_;
            std::shared_ptr<spdlog::logger> console_;
            static logger_t _logger;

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
            /**
             * @deprecated
             */
            template <typename... Ts>
            static void verbose(const Ts & ... paras)
            {
                _logger.spd_->debug(paras...);
            }

            template <typename... Ts>
            static void debug(const Ts & ... paras)
            {
                _logger.spd_->debug(paras...);
            }

            template <typename... Ts>
            static void info(const Ts & ... paras)
            {
                _logger.spd_->info(paras...);
            }

            template <typename... Ts>
            static void warn(const Ts & ... paras)
            {
                _logger.spd_->warn(paras...);
            }

            template <typename... Ts>
            static void erro(const Ts & ... paras)
            {
                _logger.spd_->error(paras...);
            }

            template <typename... Ts>
            static void console(const Ts & ... paras)
            {
                info(paras...);
                _logger.console_->warn(paras...);
            }
        };
    }
}

#endif
