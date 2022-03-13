/*
* Copyrights (c) 2014 Zhenyu Wu
* All rights reserved.
*/
#include "storage_i.h"

using namespace ploutus::db;

storage_i::journal_ptr_t storage_i::get_journal(const type_ptr_t & type)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (journals_.find(type) == journals_.end())
    {
        journals_[type] = do_new_journal(type);
    }
    return journals_[type];
}

