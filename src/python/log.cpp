/*
 * 2026 Hvate
 * All rights reserved.
 *
 * log.cpp — 日志重置与输出 C ABI。
 */
#include "export.h"
#include "ploutus/log/logger_t.h"

using namespace ploutus::log;

extern "C"
{
    C_MOD_API void logger_reset(const char* file, uint8_t level_index)
    {
        static const logger_t::level_t levels[] =
        {
            logger_t::level_t::NONE,
            logger_t::level_t::ERRO,
            logger_t::level_t::WARN,
            logger_t::level_t::INFO,
            logger_t::level_t::VERB
        };

        const size_t max_level_index = sizeof(levels) / sizeof(logger_t::level_t);
        level_index = std::min(max_level_index - 1, static_cast<size_t>(level_index));
        if (!file || strlen(file) == 0) file = "";

        logger_t::reset(file, levels[level_index]);
    }

    C_MOD_API void logger_print(const char* str, uint8_t level_index)
    {
        logger_t::print(str, static_cast<logger_t::level_t>(level_index));
    }

}
