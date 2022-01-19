/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Ping Xu
 */

#include "trading_hours_t.h"
#include "clock_range_t.h"
#include "utils.h"
#include "../log/logger_t.h"

using namespace ploutus::time;
using std::vector;
using std::string;
using ploutus::log::logger_t;
using ploutus::time::clock_range_t;
using ploutus::time::nano_in_day;
using ploutus::time::str2nano;
using ploutus::time::nano_to_string;

static const char * const _LOG = "[TRADING_HOURS]: ";

static inline bool is_day(const string & start_end)
{
    auto start_hour = std::stoull(start_end.substr(0, start_end.find(":")));
    return (start_hour>=9 && start_hour<15);
}

trading_hours_t::trading_hours_t()
{
}

void trading_hours_t::set_trading_hours(
    vector<string> trading_hours,
    const string & stime,
    const string & etime,
    vector<string> force_flat_time,
    uint64_t force_flat_seconds)
{
    trading_hours_.set_range(stime, etime);
    force_flat_nanos_ = force_flat_seconds * 1000000000;
    current_time_ = 0L;
    for (string start_end : trading_hours)
    {
        if (is_day(start_end))
        {
            day_session_.push_back(clock_range_t(start_end));
        }
        else
        {
            night_session_.push_back(clock_range_t(start_end));
        }
    }

    for (string flat_time : force_flat_time)
    {
        force_flat_time_.push_back(str2nano(flat_time));
    }
    log();
}

void trading_hours_t::set_trading_hours(
    vector<string> trading_hours,
    const string & stime,
    const string & etime,
    uint64_t force_flat_seconds)
{
    trading_hours_.set_range(stime, etime);
    force_flat_nanos_ = force_flat_seconds * 1000000000;
    current_time_ = 0L;
    
    for (string start_end : trading_hours)
    {
        if (is_day(start_end))
        {
            day_session_.push_back(clock_range_t(start_end));
        }
        else
        {
            night_session_.push_back(clock_range_t(start_end));
        }
        // use close time as force close time
        force_flat_time_.push_back(str2nano(start_end.substr(start_end.find("-")+1)));
    }
    log();
}

void trading_hours_t::set_trading_hours(
    vector<string> trading_hours,
    const string & stime,
    const string & etime)
{
    trading_hours_.set_range(stime, etime);
    force_flat_nanos_ = 0L;
    current_time_ = 0L;
    
    //no force close
    for (auto start_end : trading_hours)
    {
        if (is_day(start_end))
        {
            day_session_.push_back(clock_range_t(start_end));
        }
        else
        {
            night_session_.push_back(clock_range_t(start_end));
        }
    }
    log();
}

bool trading_hours_t::is_trading_hour(uint64_t nano)
{
    if (!trading_hours_.is_within(nano))
    {
        logger_t::warn("{} timestamp {} is NOT in trading hours",
                       _LOG, nano_to_string(nano));
        return false;
    }

    for (auto range : day_session_)
    {
        if (range.is_within(nano))
        {
            return true;
        }
    }

    for (auto range : night_session_)
    {
        if (range.is_within(nano))
        {
            return true;
        }
    }
    logger_t::info("{} timestamp {} is NOT in trading hours",
                   _LOG, nano_to_string(nano));
    return false;
}

bool trading_hours_t::is_force_close(uint64_t nano)
{
    for (auto flat : force_flat_time_)
    {
        if (nano_in_day(nano) >= nano_in_day(flat-force_flat_nanos_)
            && nano_in_day(nano) <= nano_in_day(flat))
        {
            return true;
        }
    }
    return false;
}

bool trading_hours_t::is_day_session(uint64_t nano)
{
    for (auto range : day_session_)
    {
        if (range.is_within(nano))
        {
            return true;
        }
    }
    return false;
}

uint64_t trading_hours_t::get_stime()
{
    return trading_hours_.get_start();
}


uint64_t trading_hours_t::get_etime()
{
    return trading_hours_.get_end();
}

void trading_hours_t::log()
{
    logger_t::info("{} stime {} etime {}", 
                   _LOG,
                   nano_to_string(trading_hours_.get_start()),
                   nano_to_string(trading_hours_.get_end()));

    for (auto range : day_session_)
    {
        logger_t::info("{} day_session {}-{}",
                       _LOG,
                       nano_to_string(range.get_start()),
                       nano_to_string(range.get_end()));
    }

    for (auto range : night_session_)
    {
        logger_t::info("{} night_session {}-{}",
                       _LOG,
                       nano_to_string(range.get_start()),
                       nano_to_string(range.get_end()));
    }

    for (auto flat : force_flat_time_)
    {
        logger_t::info("{} force_flat_time {}-{}",
                       _LOG,
                       nano_to_string(flat-force_flat_nanos_),
                       nano_to_string(flat));
    }
}

