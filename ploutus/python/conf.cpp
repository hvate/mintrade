/* 2016 Zhenyu Wu
 * All rights reserved.
 */

#include <ploutus/conf/conf_t.h>
#include <cassert>
#include "export.h"

using namespace ploutus::conf;

extern "C"
{
    C_MOD_API bool conf_reset(
        const char * name,
        const wchar_t * file)
    {
        assert(name);
        assert(file);
        return conf_t::reset(name, file);
    }

    C_MOD_API bool conf_merge(
        const char * name,
        const wchar_t * file)
    {
        assert(name);
        assert(file);
        return conf_t::merge(name, file);
    }

    C_MOD_API void conf_dump(
        const char * name,
        const wchar_t * file)
    {
        assert(name);
        assert(file);
        conf_t::get(name).dump(file);
    }
}
