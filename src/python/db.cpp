/* 2014 Zhenyu Wu
 * All rights reserved.
 */

#include "export.h"
#include "src/ploutus/protobuf/db_t.h"

#include <memory>

using namespace ploutus::protobuf;

extern "C"
{
    C_MOD_API void * new_file_db(const wchar_t * dir)
    {
        auto db = new std::shared_ptr<db_t> ;
        db->reset(new db_t(dir));
        return db;
    }

    C_MOD_API void del_file_db(void *db)
    {
        delete static_cast<std::shared_ptr<db_t> *>(db);
    }
}
