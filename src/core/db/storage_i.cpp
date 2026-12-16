/*
 * 2026 Hvate
 * All rights reserved.
 *
 * storage_i 实现 — 按类型标签缓存 journal_i，第一次访问时调 do_new_journal 新建。
 */

#include "storage_i.h"

using namespace ploutus::db;

storage_i::journal_ptr_t storage_i::get_journal(const type_ptr_t& type)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (journals_.find(type) == journals_.end()) journals_.try_emplace(type, do_new_journal(type));
    return journals_[type];
}

