/*
 * 2026 Hvate
 * All rights reserved.
 */

#include "conf/conf_t.h"
#include "signal_parser_t.h"
#include "symbol_parser_t.h"
#include "ploutus/log/logger_t.h"

using ploutus::conf::conf_t;
using namespace ploutus::utils;

static const char* const _DEP = "dep";
static const char* const _LEN = "len";
static const char* const _PORT = "port";
static const char* const _CONTRACT = "contract";

static const conf_t::json_t& _get_signal_json(const std::string& signal)
{
    return conf_t::get("signal")[signal];
}

std::vector<std::string> signal_parser_t::get_all_signals()
{
    std::vector<std::string> result;
    auto root = conf_t::json_t(conf_t::get("signal"));
    
    auto members = root.getMemberNames();
    for (auto it : members)
    {
        result.push_back(it);
    }
    return result;
}

bool signal_parser_t::is_valid(const std::string& signal)
{
    if (!has_port(signal))
    {
        PLOUTUS_LOGE("signal {} has NO PORT");
        return false;
    }

    if (!symbol_parser_t::has_contract(get_port(signal)))
    {
        PLOUTUS_LOGE("CANNOT find contract for PORT symbol {} in signal {}",
                       get_port(signal), signal);
        return false;
    }

    if (has_dep(signal))
    {
        if (!symbol_parser_t::has_contract(get_dep(signal)))
        {
            PLOUTUS_LOGE("CANNOT find contract for DEP symbol {} in signal {}",
                           get_port(signal), signal);
            return false;
        }
    }

    std::string var = get_var(signal);
    if (var != "bv" && var != "rel" && var != "return" && var != "tv" && var != "vi" && var != "wd" &&
        var != "dv" && var != "ov" && var != "do" && var != "ts" && var != "bd" && var != "bo")
    {
        PLOUTUS_LOGE("CANNOT find signal type {} signal {}", var, signal);
        return false;
    }

    if (has_len(signal))
    {
        if (get_len(signal) < 0)
        {
            PLOUTUS_LOGE("INVALOD len {} signal {}", get_len(signal), signal);
            return false;
        }
    }
    return true;
}

std::string signal_parser_t::get_var(const std::string& signal)
{
    return _get_signal_json(signal)["var"].asString();
}

double signal_parser_t::get_beta(const std::string& signal)
{
    return _get_signal_json(signal)["beta"].asDouble();
}

std::string signal_parser_t::get_calc(const std::string& signal)
{
    return _get_signal_json(signal)["calc"].asString();
}

std::string signal_parser_t::get_pwr(const std::string& signal)
{
    return _get_signal_json(signal)["pwr"].asString();
}

std::string signal_parser_t::get_field(const std::string& signal)
{
    return _get_signal_json(signal)["field"].asString();
}

std::string signal_parser_t::get_mode(const std::string& signal)
{
    return _get_signal_json(signal)["mode"].asString();
}

bool signal_parser_t::has_len(const std::string& signal)
{
    return _get_signal_json(signal).isMember(_LEN);
}

int signal_parser_t::get_len(const std::string& signal)
{
    return _get_signal_json(signal)["len"].asInt();
}

uint64_t signal_parser_t::get_std(const std::string& signal)
{
    return _get_signal_json(signal)["std"].asUInt64();
}

std::string signal_parser_t::get_port(const std::string& signal)
{
    return _get_signal_json(signal)[_PORT].asString();
}

bool signal_parser_t::has_port(const std::string& signal)
{
    return _get_signal_json(signal).isMember(_PORT);
}

std::string signal_parser_t::get_dep(const std::string& signal)
{
    assert(has_dep(signal));
    return _get_signal_json(signal)[_DEP].asString();
}

bool signal_parser_t::has_dep(const std::string& signal)
{
    return _get_signal_json(signal).isMember(_DEP);
}

