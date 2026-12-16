/*
 * 2026 Hvate
 * All rights reserved.
 *
 * db_i 实现 — 按合约缓存 storage_i，第一次访问时调 do_new_storage 新建。
 */

#include "db_i.h"

using namespace ploutus::db;

db_i::storage_ptr_t db_i::get_storage(const instr_t& instr)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (storages_.find(instr) == storages_.end()) storages_.try_emplace(instr, do_new_storage(instr));
    return storages_[instr];
}
