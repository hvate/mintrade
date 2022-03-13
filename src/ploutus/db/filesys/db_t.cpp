/*
* Copyrights (c) 2014 Zhenyu Wu
* All rights reserved.
*/
#include "db_t.h"
#include "storage_t.h"
#include <cassert>

using namespace ploutus::db::filesys;
using ploutus::db::db_i;

db_t::db_t(const boost::filesystem::path & dir)
    : dir_(dir)
{
}

db_t::storage_ptr_t db_t::do_new_storage(const std::string & instr)
{
    using boost::filesystem::path;
    assert(!instr.empty());
    return storage_ptr_t(new storage_t(dir_ / path(instr)));
}



