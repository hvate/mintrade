/*
 * Copyright 2014 YanYun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Zyan Wu
 */

#include "logger_t.h"
#include <boost/filesystem/path.hpp>

using namespace ploutus::log;

logger_t logger_t::_logger;

logger_t::logger_t()
{
    spdlog::set_pattern("%Y-%m-%d %H:%M:%S.%F %t [%l] %v %#");
    spdlog::set_async_mode(8192);
    console_ = spdlog::stdout_logger_mt("console");
    console_->set_level(spdlog::level::off);
    spd_ = spdlog::stdout_logger_mt("log");
}

void logger_t::reset(const std::string& file, level_t level)
{
    _logger.spd_.reset();
    spdlog::drop("log");
    if (file.size())
    {
        _logger.spd_ = spdlog::create<spdlog::sinks::simple_file_sink_mt>("log", boost::filesystem::path(file).string());
        _logger.console_->set_level(spdlog::level::notice);
    }
    else
    {
        _logger.spd_ = spdlog::stdout_logger_mt("log");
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
            debug(str);
            break;
        case level_t::INFO:
            info(str);
            break;
        case level_t::WARN:
            warn(str);
            break;
        case level_t::ERRO:
            erro(str);
            break;
        case level_t::NONE:
            _logger.spd_->flush();
            break;
        default:
            break;
    }
}
