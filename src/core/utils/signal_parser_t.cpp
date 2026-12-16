/*
 * 2026 Hvate
 * All rights reserved.
 *
 * signal_parser_t 实现 — 各参数的读取，is_valid 在缺端口或端口找不到合约时记错误日志。
 */

#include "conf/conf_t.h"
#include "signal_parser_t.h"
#include "symbol_parser_t.h"
#include "ploutus/log/logger_t.h"

using ploutus::conf::conf_t;
using namespace ploutus::utils;
namespace json = ploutus::json;

static const char* const _DEP = "dep";
static const char* const _LEN = "len";
static const char* const _PORT = "port";
static const char* const _CONTRACT = "contract";

static json::result_t _get_signal_json(const std::string& signal)
{
    return conf_t::get("signal")[signal];
}

std::vector<std::string> signal_parser_t::get_all_signals()
{
    return json::member_names(conf_t::json_t(conf_t::get("signal")));
}

bool signal_parser_t::is_valid(const std::string& signal)
{
    if (!has_port(signal))
    {
        PLOUTUS_LOGE("[signal_parser] signal {} has NO PORT", signal);
        return false;
    }

    if (!symbol_parser_t::has_contract(get_port(signal)))
    {
        PLOUTUS_LOGE("[signal_parser] CANNOT find contract for PORT symbol {} in signal {}", get_port(signal), signal);
        return false;
    }

    if (has_dep(signal))
    {
        if (!symbol_parser_t::has_contract(get_dep(signal)))
        {
            PLOUTUS_LOGE("[signal_parser] CANNOT find contract for DEP symbol {} in signal {}", get_dep(signal), signal);
            return false;
        }
    }

    std::string var = get_var(signal);
    if (var != "bv" && var != "rel" && var != "return" && var != "tv" && var != "vi" && 
        var != "wd" && var != "dv" && var != "ov" && var != "do" && var != "ts" && var != "bd" && var != "bo")
    {
        PLOUTUS_LOGE("[signal_parser] CANNOT find signal type {} signal {}", var, signal);
        return false;
    }

    if (has_len(signal))
    {
        if (get_len(signal) < 0)
        {
            PLOUTUS_LOGE("[signal_parser] INVALID len {} signal {}", get_len(signal), signal);
            return false;
        }
    }
    return true;
}

std::string signal_parser_t::get_var(const std::string& signal)
{
    return json::as_string(_get_signal_json(signal)["var"]);
}

double signal_parser_t::get_beta(const std::string& signal)
{
    return json::as_double(_get_signal_json(signal)["beta"]);
}

std::string signal_parser_t::get_calc(const std::string& signal)
{
    return json::as_string(_get_signal_json(signal)["calc"]);
}

std::string signal_parser_t::get_pwr(const std::string& signal)
{
    return json::as_string(_get_signal_json(signal)["pwr"]);
}

std::string signal_parser_t::get_field(const std::string& signal)
{
    return json::as_string(_get_signal_json(signal)["field"]);
}

std::string signal_parser_t::get_mode(const std::string& signal)
{
    return json::as_string(_get_signal_json(signal)["mode"]);
}

bool signal_parser_t::has_len(const std::string& signal)
{
    return json::has(_get_signal_json(signal), _LEN);
}

int signal_parser_t::get_len(const std::string& signal)
{
    return json::as_int(_get_signal_json(signal)["len"]);
}

uint64_t signal_parser_t::get_std(const std::string& signal)
{
    return json::as_uint64(_get_signal_json(signal)["std"]);
}

std::string signal_parser_t::get_port(const std::string& signal)
{
    return json::as_string(_get_signal_json(signal)[_PORT]);
}

bool signal_parser_t::has_port(const std::string& signal)
{
    return json::has(_get_signal_json(signal), _PORT);
}

std::string signal_parser_t::get_dep(const std::string& signal)
{
    return json::as_string(_get_signal_json(signal)[_DEP]);
}

bool signal_parser_t::has_dep(const std::string& signal)
{
    return json::has(_get_signal_json(signal), _DEP);
}

