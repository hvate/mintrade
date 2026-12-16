/*
 * 2026 Hvate
 * All rights reserved.
 *
 * conf.cpp — conf.add / merge / dump 的 C ABI。
 */
#include "export.h"
#include "ploutus/conf/conf_t.h"

#include <assert.h>

using namespace ploutus::conf;

extern "C"
{
    C_MOD_API bool conf_reset(const char* name, const wchar_t* file)
    {
        assert(name);
        assert(file);
        return conf_t::reset(name, file);
    }

    C_MOD_API bool conf_merge(const char* name, const wchar_t* file)
    {
        assert(name);
        assert(file);
        return conf_t::merge(name, file);
    }

    C_MOD_API void conf_dump(const char* name, const wchar_t* file)
    {
        assert(name);
        assert(file);
        conf_t::get(name).dump(file);
    }
}
