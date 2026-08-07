/*
 * 2026 Hvate
 * All rights reserved.
 */

#include "db_i.h"

using namespace ploutus::db;

db_i::storage_ptr_t db_i::get_storage(const instr_t& instr)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (storages_.find(instr) == storages_.end())
    {
        storages_.try_emplace(instr, do_new_storage(instr));
    }
    return storages_[instr];
}
