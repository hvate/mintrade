/*
* Copyrights (c) 2014 Zhenyu Wu
* All rights reserved.
*/
#include "journal_i.h"

using namespace ploutus::db;
using ploutus::time::calendar_time_t;

journal_i::journal_i(type_ptr_t type)
    : type_(type)
{
}

journal_i::type_ptr_t journal_i::type() const
{
    return type_;
}
bool journal_i::is_time_stale(
    const calendar_time_t & now,
    const calendar_time_t & latest)
{
    if (now > latest)
    {
        return false;
    }
    if (type_->is_multiple_entries_sametime() && now == latest)
    {
        return false;
    }
    return true;
}


