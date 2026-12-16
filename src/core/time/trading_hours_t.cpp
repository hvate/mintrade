/*
 * 2026 Hvate
 * All rights reserved.
 *
 * trading_hours_t 实现 — 时段分日夜盘、整体起止自动放宽、强平窗口；判定都按钟点（nano_in_day）比较。
 */

#include "utils.h"
#include "trading_hours_t.h"
#include "ploutus/log/logger_t.h"

#include <algorithm>

using namespace ploutus::time;
using ploutus::time::str2nano;
using ploutus::time::nano_in_day;
using ploutus::time::clock_range_t;
using ploutus::time::nano_to_string;
using ploutus::time::clock_nano_to_string;

static const char* const k_log_tag = "[trading_hours]";

// "HH:MM[:SS]" 的小时（"9:00" 这种一位数也认）
static inline int hour_of(const std::string& hhmm)
{
    return std::stoi(hhmm.substr(0, hhmm.find(':')));
}

// 时段 "HH:MM-HH:MM" 归日盘还是夜盘（只用于 is_day_session 和日志）：起止都在 9～15 点之间是日盘，跨零点的是夜盘
static inline bool is_day(const std::string& start_end)
{
    const auto dash = start_end.find("-");
    const int start_hour = hour_of(start_end.substr(0, dash));
    const int end_hour = hour_of(start_end.substr(dash + 1));
    if (start_hour > end_hour) return false;
    return start_hour >= 9 && end_hour <= 15;
}

// 整体起止取 stime / etime，不够覆盖各时段的就放宽到覆盖
static void expand_trading_hours_envelope(clock_range_t& envelope,
    const std::vector<clock_range_t>& day_session,
    const std::vector<clock_range_t>& night_session,
    const std::string& stime, const std::string& etime)
{
    uint64_t env_start = nano_in_day(str2nano(stime));
    uint64_t env_end   = nano_in_day(str2nano(etime));
    const uint64_t orig_start = env_start;
    const uint64_t orig_end   = env_end;

    for (const auto* sessions : {&day_session, &night_session})
    {
        for (const auto& range : *sessions)
        {
            env_start = std::min(env_start, nano_in_day(range.get_start()));
            env_end   = std::max(env_end,   nano_in_day(range.get_end()));
        }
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

void trading_hours_t::set_trading_hours(const std::vector<std::string>& trading_hours, const std::string& stime, const std::string& etime,
    const std::vector<std::string>& force_flat_time, uint64_t force_flat_seconds)
{
    std::vector<uint64_t> flat_times;
    for (const auto& flat_time : force_flat_time)
    {
        flat_times.push_back(str2nano(flat_time));
    }
    reset(trading_hours, stime, etime, std::move(flat_times), force_flat_seconds);
}

void trading_hours_t::set_trading_hours(const std::vector<std::string>& trading_hours, const std::string& stime, const std::string& etime, uint64_t force_flat_seconds)
{
    // 每段的收盘就是强平时刻
    std::vector<uint64_t> flat_times;
    for (const auto& start_end : trading_hours)
    {
        flat_times.push_back(str2nano(start_end.substr(start_end.find("-") + 1)));
    }
    reset(trading_hours, stime, etime, std::move(flat_times), force_flat_seconds);
}

void trading_hours_t::set_trading_hours(const std::vector<std::string>& trading_hours, const std::string& stime, const std::string& etime)
{
    reset(trading_hours, stime, etime, {}, 0);
}

void trading_hours_t::reset(const std::vector<std::string>& trading_hours, const std::string& stime, const std::string& etime,
    std::vector<uint64_t> force_flat_time, uint64_t force_flat_seconds)
{
    force_flat_nanos_ = force_flat_seconds * sec_to_nano;
    force_flat_time_ = std::move(force_flat_time);
    day_session_.clear();
    night_session_.clear();

    for (const auto& start_end : trading_hours)
    {
        auto& sessions = is_day(start_end) ? day_session_ : night_session_;
        sessions.push_back(clock_range_t(start_end));
    }

    build_force_close_windows();
    expand_trading_hours_envelope(trading_hours_, day_session_, night_session_, stime, etime);
    log();
}

bool trading_hours_t::is_trading_hour(uint64_t nano) const
{
    if (!trading_hours_.is_within(nano))
    {
        PLOUTUS_LOGW("{} timestamp {} is NOT in trading hours", k_log_tag, nano_to_string(nano));
        return false;
    }

    for (const auto* sessions : {&day_session_, &night_session_})
    {
        for (const auto& range : *sessions)
        {
            if (range.is_within(nano)) return true;
        }
    }

    PLOUTUS_LOGD("{} timestamp {} is NOT in trading hours", k_log_tag, nano_to_string(nano));
    return false;
}

// 强平窗口 = [强平时刻 − force_flat_seconds, 强平时刻所在时段的收盘]。
// 强平时刻落在两个相接时段的分界上（如 10:15）时取收盘较早的那段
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
                const uint64_t session_start = nano_in_day(range.get_start());
                const uint64_t session_end   = nano_in_day(range.get_end());
                if (session_start <= flat_in_day && flat_in_day <= session_end && (!inside_session || session_end < end))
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

bool trading_hours_t::is_force_close(uint64_t nano) const
{
    const uint64_t now = nano_in_day(nano);
    for (const auto& [start, end] : force_close_windows_)
    {
        if (now >= start && now <= end) return true;
    }
    return false;
}

bool trading_hours_t::is_day_session(uint64_t nano) const
{
    for (const auto& range : day_session_)
    {
        if (range.is_within(nano)) return true;
    }
    return false;
}

uint64_t trading_hours_t::get_stime() const
{
    return trading_hours_.get_start();
}

uint64_t trading_hours_t::get_etime() const
{
    return trading_hours_.get_end();
}

void trading_hours_t::log() const
{
    PLOUTUS_LOGI("{} stime {} etime {}", k_log_tag, clock_nano_to_string(trading_hours_.get_start()), clock_nano_to_string(trading_hours_.get_end()));
    for (const auto& range : day_session_)
    {
        PLOUTUS_LOGI("{} day_session {}-{}", k_log_tag, clock_nano_to_string(range.get_start()), clock_nano_to_string(range.get_end()));
    }

    for (const auto& range : night_session_)
    {
        PLOUTUS_LOGI("{} night_session {}-{}", k_log_tag, clock_nano_to_string(range.get_start()), clock_nano_to_string(range.get_end()));
    }

    for (size_t i = 0; i < force_flat_time_.size() && i < force_close_windows_.size(); ++i)
    {
        PLOUTUS_LOGI("{} force_flat_time {} close_only {}-{}", k_log_tag, clock_nano_to_string(force_flat_time_[i]),
            clock_nano_to_string(force_close_windows_[i].first), clock_nano_to_string(force_close_windows_[i].second));
    }
}
