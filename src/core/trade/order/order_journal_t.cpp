/*
 * 2026 Hvate
 * All rights reserved.
 *
 * order_journal_t.cpp — Ts 订单流水文件的读写。
 */
#include "order_journal_t.h"
#include "ploutus/log/logger_t.h"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <unistd.h>
#include <algorithm>


using namespace ploutus::trade;

namespace
{
    const char* const k_log_tag = "[order_journal]";

    std::map<std::string, std::string> parse_fields(std::istringstream& in)
    {
        std::map<std::string, std::string> fields;
        std::string token;
        while (in >> token)
        {
            const auto eq = token.find('=');
            if (eq != std::string::npos) fields[token.substr(0, eq)] = token.substr(eq + 1);
        }
        return fields;
    }

    std::string field(const std::map<std::string, std::string>& fields, const char* key)
    {
        const auto it = fields.find(key);
        return it == fields.end() ? std::string() : it->second;
    }

    int64_t field_i64(const std::map<std::string, std::string>& fields, const char* key)
    {
        return std::strtoll(field(fields, key).c_str(), nullptr, 10);
    }

    uint64_t field_u64(const std::map<std::string, std::string>& fields, const char* key)
    {
        return std::strtoull(field(fields, key).c_str(), nullptr, 10);
    }

    double field_double(const std::map<std::string, std::string>& fields, const char* key)
    {
        const auto value = field(fields, key);
        return value.empty() ? NAN : std::strtod(value.c_str(), nullptr);
    }

    std::string format_double(const double value)
    {
        std::ostringstream out;
        out.precision(15);
        out << value;
        return out.str();
    }
} // namespace

order_journal_t::~order_journal_t()
{
    if (file_) std::fclose(file_);
}

bool order_journal_t::open(const std::string& path)
{
    if (file_)
    {
        PLOUTUS_LOGW("{} already open path={}", k_log_tag, path_);
        return false;
    }

    std::size_t lines = 0;
    std::size_t bad = 0;
    {
        std::ifstream in(path);
        std::string line;
        while (std::getline(in, line))
        {
            if (!line.empty() && line.back() == '\r') line.pop_back();

            if (line.empty()) continue;
            ++lines;
            if (!apply_line(line, orders_)) ++bad;
        }
    }

    for (const auto& entry : orders_)
    {
        max_ts_id_ = std::max(max_ts_id_, entry.first);
    }

    file_ = std::fopen(path.c_str(), "a");
    if (!file_)
    {
        PLOUTUS_LOGE("{} open failed path={}", k_log_tag, path);
        orders_.clear();
        max_ts_id_ = 0;
        return false;
    }
    path_ = path;

    if (bad != 0)
    {
        // 最后一行可能在崩溃时只写了一半
        PLOUTUS_LOGW("{} skipped unreadable lines count={} path={}", k_log_tag, bad, path);
    }
    PLOUTUS_LOGI("{} opened path={} lines={} orders={} max_ts_id={}", k_log_tag, path, lines, orders_.size(), max_ts_id_);
    return true;
}

bool order_journal_t::apply_line(const std::string& line, std::map<uint64_t, journal_order_t>& orders)
{
    std::istringstream in(line);
    std::string event;
    in >> event;
    const auto fields = parse_fields(in);
    const uint64_t ts_id = field_u64(fields, "ts_id");
    if (ts_id == 0) return false;

    if (event == "place")
    {
        auto& order = orders[ts_id];
        order.ts_id = ts_id;
        order.owner = field(fields, "owner");
        order.contract = field(fields, "contract");
        order.price = field_double(fields, "price");
        order.volume = field_i64(fields, "volume");
        order.direction = static_cast<place_order_t::direction_t>(field_i64(fields, "direction"));
        order.time_condition = static_cast<place_order_t::time_condition_t>(field_i64(fields, "tc"));
        order.remain = order.volume;
        // 发单前预取了柜台单号的，单号和会话在 place 行里；没有的等 bind 行
        const uint64_t td_id = field_u64(fields, "td_id");
        if (td_id != 0) order.td_id = td_id;

        const auto session = field(fields, "session");
        if (!session.empty()) order.session = session;
        order.has_place = !order.contract.empty() && order.volume != 0;
        return order.has_place;
    }

    if (event == "bind")
    {
        auto& order = orders[ts_id];
        order.ts_id = ts_id;
        order.td_id = field_u64(fields, "td_id");
        const auto session = field(fields, "session");
        if (!session.empty()) order.session = session;
        return true;
    }

    if (event == "report")
    {
        auto& order = orders[ts_id];
        order.ts_id = ts_id;
        order.status = static_cast<int>(field_i64(fields, "status"));
        order.filled = field_i64(fields, "filled");
        order.cancel = field_i64(fields, "cancel");
        order.remain = field_i64(fields, "remain");
        order.done = field_i64(fields, "done") != 0;
        const double avg = field_double(fields, "avg_px");
        if (std::isfinite(avg)) order.avg_px = avg;

        const auto exch_id = field(fields, "exch_id");
        if (!exch_id.empty()) order.exch_id = exch_id;
        return true;
    }

    if (event == "cancel")
    {
        auto& order = orders[ts_id];
        order.ts_id = ts_id;
        ++order.cancel_requests;
        return true;
    }
    return false;
}

void order_journal_t::record_place(const uint64_t ts_id, const std::string& owner, const place_order_t& order, const uint64_t td_id,
                                   const std::string& session)
{
    // 发单路径上：一次预留，逐段追加，不拼临时串
    std::string line;
    line.reserve(192);
    line += "place ts_id=";
    line += std::to_string(ts_id);
    line += " owner=";
    line += clean(owner);
    line += " contract=";
    line += clean(order.contract());
    line += " price=";
    line += format_double(order.price());
    line += " volume=";
    line += std::to_string(order.volume());
    line += " direction=";
    line += std::to_string(static_cast<int>(order.direction()));
    line += " tc=";
    line += std::to_string(static_cast<int>(order.time_condition()));
    if (td_id != 0)
    {
        line += " td_id=";
        line += std::to_string(td_id);
        line += " session=";
        line += clean(session);
    }
    write_line(line, true);
}

void order_journal_t::record_bind(const uint64_t ts_id, const uint64_t td_id, const std::string& session)
{
    write_line("bind ts_id=" + std::to_string(ts_id)
        + " td_id=" + std::to_string(td_id)
        + " session=" + clean(session), true);
}

void order_journal_t::record_report(const uint64_t ts_id, const order_result_t& result)
{
    std::string line = "report ts_id=" + std::to_string(ts_id)
        + " status=" + std::to_string(static_cast<int>(result.status()))
        + " filled=" + std::to_string(result.filled_volume())
        + " cancel=" + std::to_string(result.cancel_volume())
        + " remain=" + std::to_string(result.remain_volume())
        + " done=" + (result.done() ? "1" : "0");
    if (result.has_avg_filled_px() && std::isfinite(result.avg_filled_px())) line += " avg_px=" + format_double(result.avg_filled_px());

    if (!result.exchange_id().empty()) line += " exch_id=" + clean(result.exchange_id());
    // 只有终态落盘；中间回报是累计量，丢了也会被后续回报覆盖
    write_line(line, result.done());
}

void order_journal_t::record_cancel(const uint64_t ts_id)
{
    write_line("cancel ts_id=" + std::to_string(ts_id), false);
}

void order_journal_t::write_line(const std::string& line, const bool durable)
{
    if (!file_) return;

    if (std::fputs(line.c_str(), file_) < 0 || std::fputc('\n', file_) == EOF || std::fflush(file_) != 0)
    {
        PLOUTUS_LOGE("{} write failed path={}", k_log_tag, path_);
        return;
    }

    // fflush 只把数据交给内核，掉电/宕机仍会丢；place/bind/终态要真正落盘，重启恢复才可信
    if (durable && ::fdatasync(::fileno(file_)) != 0)
    {
        PLOUTUS_LOGE("{} fdatasync failed path={} errno={}", k_log_tag, path_, errno);
    }
}

std::string order_journal_t::clean(const std::string& value)
{
    // 值内不能有空白（CTP 的 OrderSysID 左侧补空格），去掉首尾空白，中间的换成下划线
    const auto first = value.find_first_not_of(" \t");
    if (first == std::string::npos) return std::string();

    const auto last = value.find_last_not_of(" \t");
    std::string out = value.substr(first, last - first + 1);
    for (auto& c : out)
    {
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '=') c = '_';
    }
    return out;
}
