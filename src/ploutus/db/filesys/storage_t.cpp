/*
* Copyrights (c) 2014 Zhenyu Wu
* All rights reserved.
*/
#include "storage_t.h"
#include "journal_t.h"
#include <cassert>

using namespace ploutus::db::filesys;
using boost::filesystem::path;

storage_t::storage_t(const path & dir)
    : dir_(dir)
{
}


storage_t::journal_ptr_t storage_t::do_new_journal(const storage_t::type_ptr_t & type)
{
    assert(!type->tag().empty());
    return journal_ptr_t(new journal_t(type, dir_));
}
