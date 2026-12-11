/*
 * 2026 Hvate
 * All rights reserved.
 */

#include "utils.h"
#include "trading_hours_t.h"
#include "ploutus/log/logger_t.h"

using namespace ploutus::time;
using ploutus::time::str2nano;
using ploutus::time::nano_in_day;
using ploutus::time::clock_range_t;
using ploutus::time::nano_to_string;
using ploutus::time::clock_nano_to_string;

static const char* const k_log_tag = "[trading_hours]";

// Classify a config session "HH:MM-HH:MM" into day vs night buckets (logging / is_day_session only).
// Day: start_hour >= 9 && end_hour <= 15. Overnight spans (start_hour > end_hour) are night.
static inline int hour_from_hhmm(const std::string& hhmm)
{
    return (hhmm[0] - '0') * 10 + (hhmm[1] - '0');
}

static inline bool is_day(const std::string& start_end)
{
    const auto dash = start_end.find("-");
    const int start_hour = hour_from_hhmm(start_end.substr(0, dash));
    const int end_hour = hour_from_hhmm(start_end.substr(dash + 1));
    if (start_hour > end_hour)
    {
        return false;
    }
    return start_hour >= 9 && end_hour <= 15;
}

static void expand_trading_hours_envelope(clock_range_t& envelope,
    const std::vector<clock_range_t>& day_session,
    const std::vector<clock_range_t>& night_session,
    const std::string& stime, const std::string& etime)
{
    uint64_t env_start = nano_in_day(str2nano(stime));
    uint64_t env_end   = nano_in_day(str2nano(etime));
    const uint64_t orig_start = env_start;
    const uint64_t orig_end   = env_end;

    for (const auto& range : day_session)
    {
        env_start = std::min(env_start, nano_in_day(range.get_start()));
        env_end   = std::max(env_end,   nano_in_day(range.get_end()));
    }

    for (const auto& range : night_session)
    {
        env_start = std::min(env_start, nano_in_day(range.get_start()));
        env_end   = std::max(env_end,   nano_in_day(range.get_end()));
    }

    if (env_start != orig_start || env_end != orig_end)
    {
        PLOUTUS_LOGI("{} expanded envelope from {}-{} to {}-{}",
            k_log_tag,
            clock_nano_to_string(orig_start), clock_nano_to_string(orig_end),
            clock_nano_to_string(env_start), clock_nano_to_string(env_end));
    }

    envelope.set_range(env_start, env_end);
}

trading_hours_t::trading_hours_t()
{
}

void trading_hours_t::set_trading_hours(std::vector<std::string> trading_hours, const std::string& stime, const std::string& etime, std::vector<std::string> force_flat_time, uint64_t force_flat_seconds)
{
    current_time_ = 0L;
    force_flat_nanos_ = force_flat_seconds * 1000000000;

    day_session_.clear();
    night_session_.clear();
    force_flat_time_.clear();    // force close time

    for (std::string start_end : trading_hours)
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

    for (std::string flat_time : force_flat_time)
    {
        force_flat_time_.push_back(str2nano(flat_time));
    }

    build_force_close_windows();
    expand_trading_hours_envelope(trading_hours_, day_session_, night_session_, stime, etime);
    log();
}

void trading_hours_t::set_trading_hours(std::vector<std::string> trading_hours, const std::string& stime, const std::string& etime, uint64_t force_flat_seconds)
{
    current_time_ = 0L;
    force_flat_nanos_ = force_flat_seconds * 1000000000;

    day_session_.clear();
    night_session_.clear();
    force_flat_time_.clear();    // force close time

    for (std::string start_end : trading_hours)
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

    build_force_close_windows();
    expand_trading_hours_envelope(trading_hours_, day_session_, night_session_, stime, etime);
    log();
}

void trading_hours_t::set_trading_hours(std::vector<std::string> trading_hours, const std::string& stime, const std::string& etime)
{
    current_time_ = 0L;
    force_flat_nanos_ = 0L;

    day_session_.clear();
    night_session_.clear();
    force_flat_time_.clear();    // force close time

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

    build_force_close_windows();
    expand_trading_hours_envelope(trading_hours_, day_session_, night_session_, stime, etime);
    log();
}

bool trading_hours_t::is_trading_hour(uint64_t nano)
{
    if (!trading_hours_.is_within(nano))
    {
        PLOUTUS_LOGW("{} timestamp {} is NOT in trading hours", k_log_tag, nano_to_string(nano));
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

    PLOUTUS_LOGD("{} timestamp {} is NOT in trading hours", k_log_tag, nano_to_string(nano));
    return false;
}

/*
 * 强平区间 = [强平时刻 − force_flat_seconds, 强平时刻所在交易时段的收盘]。
 * 强平时刻落在两个相接时段的分界上（如 10:15）时取收盘较早的那段，区间与以前相同。
 */
void trading_hours_t::build_force_close_windows()
{
    force_close_windows_.clear();
    for (const uint64_t flat : force_flat_time_)
    {
        const uint64_t flat_in_day = nano_in_day(flat);
        uint64_t end = flat_in_day;
        bool inside_session = false;
        for (const auto* sessions : {&day_session_, &night_session_})
        {
            for (const auto& range : *sessions)
            {
                const uint64_t session_strat = nano_in_day(range.get_start());
                const uint64_t session_end   = nano_in_day(range.get_end());
                if (session_strat <= flat_in_day && flat_in_day <= session_end && (!inside_session || session_end < end))
                {
                    end = session_end;
                    inside_session = true;
                }
            }
        }

        if (!inside_session)
        {
            PLOUTUS_LOGW("{} force_flat_time {} is not inside any trading session", k_log_tag, clock_nano_to_string(flat));
        }
        force_close_windows_.emplace_back(nano_in_day(flat - force_flat_nanos_), end);
    }
}

bool trading_hours_t::is_force_close(uint64_t nano)
{
    const uint64_t now = nano_in_day(nano);
    for (const auto& [start, end] : force_close_windows_)
    {
        if (now >= start && now <= end)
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
    PLOUTUS_LOGI("{} stime {} etime {}", k_log_tag, clock_nano_to_string(trading_hours_.get_start()), clock_nano_to_string(trading_hours_.get_end()));
    for (auto range : day_session_)
    {
        PLOUTUS_LOGI("{} day_session {}-{}", k_log_tag, clock_nano_to_string(range.get_start()), clock_nano_to_string(range.get_end()));
    }

    for (auto range : night_session_)
    {
        PLOUTUS_LOGI("{} night_session {}-{}", k_log_tag, clock_nano_to_string(range.get_start()), clock_nano_to_string(range.get_end()));
    }

    for (size_t i = 0; i < force_flat_time_.size() && i < force_close_windows_.size(); ++i)
    {
        PLOUTUS_LOGI("{} force_flat_time {} close_only {}-{}", k_log_tag, clock_nano_to_string(force_flat_time_[i]),
            clock_nano_to_string(force_close_windows_[i].first), clock_nano_to_string(force_close_windows_[i].second));
    }
}

