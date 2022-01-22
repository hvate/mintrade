/*
* Copyrights (c) 2014 Zhenyu Wu
* All rights reserved.
*/
#include "db_i.h"

using namespace ploutus::db;

db_i::storage_ptr_t db_i::get_storage(const instr_t & instr)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (stos_.find(instr) == stos_.end())
    {
        stos_[instr] = do_new_storage(instr);
    }
    return stos_[instr];
}
