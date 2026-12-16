/*
 * 2026 Hvate
 * All rights reserved.
 *
 * protobuf::db_t 实现 — 建根目录，按日期取或新建 storage_t。
 */

#include "db_t.h"

using namespace ploutus::protobuf;

db_t::db_t(const boost::filesystem::path& root)
  : root_(root)
{
    boost::filesystem::create_directories(root);
}

std::shared_ptr<storage_t> db_t::get_storage(const std::string& date)
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto storage = stos_[date].lock();
    if (!storage) stos_[date] = storage = std::shared_ptr<storage_t>(new storage_t(root_/date));
    return storage;
}
