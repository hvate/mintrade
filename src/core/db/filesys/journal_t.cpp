/*
 * 2026 Hvate
 * All rights reserved.
 *
 * filesys::journal_t 实现 — 列出目录里的日期文件、启动时读出最后一条记录的时间、按日期倒序取最近 n 条。
 */

#include "journal_t.h"

#include <set>
#include <regex>

using namespace ploutus::db::filesys;
using ploutus::db::journal_i;
using ploutus::time::calendar_time_t;
using ploutus::utils::date_deserializer_t;

using boost::filesystem::path;

static inline std::set<std::string> _find_dates(const path& dir, const std::string& tag)
{
    std::set<std::string> dates;
    if (!boost::filesystem::exists(dir) || !boost::filesystem::is_directory(dir)) return dates;

    const std::string postfix = (tag == "tick" ? "" : ("." + tag)) + ".txt";
    const std::string expr("\\d{8}" + postfix);
    const std::regex filter(expr);

    boost::filesystem::directory_iterator end;
    for (boost::filesystem::directory_iterator i(dir); i != end; ++i)
    {
        if (!boost::filesystem::is_regular_file(i->path())) continue;

        std::smatch what;
        auto leaf = i->path().filename().string();
        if (!std::regex_match(leaf, what, filter)) continue;

        dates.insert(leaf.substr(0, 8));
    }
    return dates;
}

static inline calendar_time_t _find_latest(const path& dir, journal_t::type_ptr_t type)
{
    auto entry = type->new_entry();
    auto dates = _find_dates(dir, type->tag());
    if (dates.empty()) return calendar_time_t();

    auto latest_date = *dates.rbegin();
    date_deserializer_t reader(dir, *dates.rbegin(), type->tag());

    while (!reader.is_end())
    {
        entry->deserialize(reader);
    }

    return entry->get_time();
}

journal_t::journal_t(journal_i::type_ptr_t type, const boost::filesystem::path dir)
  : journal_i(type),
    dir_(dir),
    writer_(dir, type->tag()),
    latest_(_find_latest(dir, type))
{
}

bool journal_t::append(entry_ptr_t entry)
{
    std::unique_lock<std::mutex> lock(mutex_);
    auto now = entry->get_time();
    entry->serialize(writer_);
    latest_ = now;
    return true;
}

std::vector<journal_t::entry_ptr_t> journal_t::tail(size_t n) const
{
    std::vector<entry_ptr_t> n_entries;
    auto dates = _find_dates(dir_, type()->tag());
    for (auto d = dates.rbegin(); d != dates.rend() && n_entries.size() < n; ++d)
    {
        std::vector<entry_ptr_t> d_entries;
        date_deserializer_t reader(dir_, *d, type()->tag());
        while (!reader.is_end())
        {
            auto entry = type()->new_entry();
            entry->deserialize(reader);
            d_entries.push_back(entry);
        }

        size_t to_skip = 0;
        auto remain = n - n_entries.size();
        if (d_entries.size() > remain) to_skip = d_entries.size() - remain;

        n_entries.insert(n_entries.begin(), d_entries.begin() + to_skip, d_entries.end());
    }
    return n_entries;
}
