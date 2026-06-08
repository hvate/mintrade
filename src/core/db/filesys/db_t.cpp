/*
 * 2026 Hvate
 * All rights reserved.
 */
#include "db_t.h"


using boost::filesystem::path;
using namespace ploutus::db::filesys;

db_t::db_t(const boost::filesystem::path& dir)
    : dir_(dir)
{
}

db_t::storage_ptr_t db_t::do_new_storage(const std::string& instr)
{
    assert(!instr.empty());
    return storage_ptr_t(new storage_t(dir_ / path(instr)));
}



