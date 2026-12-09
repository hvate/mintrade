/*
 * 2026 Hvate
 * All rights reserved.
 */

#include "conf/conf_t.h"
#include "symbol_parser_t.h"

#include <math.h>

using ploutus::conf::conf_t;
using namespace ploutus::utils;

static const char* const _MAX_PRICE = "max_price";
static const char* const _MIN_PRICE = "min_price";

static const conf_t::json_t& _get_symbol_json(const std::string& symbol)
{
    return conf_t::get("symbol")[symbol];
}

std::string symbol_parser_t::get_contract(const std::string& symbol)
{
    return _get_symbol_json(symbol)["contract"].asString();
}

std::string symbol_parser_t::get_symbol(const std::string& contract)
{
    auto root = conf_t::json_t(conf_t::get("symbol"));
    auto symbols = root.getMemberNames();
    for (auto symbol : symbols)
    {
        if (get_contract(symbol)==contract)
        {
            return symbol;
        }
    }
    return "";
}

bool symbol_parser_t::has_contract(const std::string& symbol)
{
    return _get_symbol_json(symbol).isMember("contract");
}

// symbol 与 contract 都是一维映射，最多反查一次。
// 原实现用递归：get_symbol 查不到时返回 ""，而 has_contract("") 恒为假，
// 于是 get_multiplier("") -> get_symbol("") -> "" 无限递归，
// 每层 get_symbol 还整棵拷贝 Json 配置树，最终耗尽堆导致 malloc 里 SIGSEGV。
// 这里改为一次性解析，查不到返回 NAN，与 get_max_price/get_min_price 的约定一致。
static std::string resolve_symbol(const std::string& symbol_or_contract)
{
    if (symbol_parser_t::has_contract(symbol_or_contract))
    {
        return symbol_or_contract;
    }
    return symbol_parser_t::get_symbol(symbol_or_contract);
}

double symbol_parser_t::get_multiplier(const std::string& symbol)
{
    const std::string resolved = resolve_symbol(symbol);
    if (resolved.empty() || !has_contract(resolved))
    {
        return NAN;
    }
    return _get_symbol_json(resolved)["multiplier"].asDouble();
}

double symbol_parser_t::get_ticksize(const std::string& symbol)
{
    const std::string resolved = resolve_symbol(symbol);
    if (resolved.empty() || !has_contract(resolved))
    {
        return NAN;
    }
    return _get_symbol_json(resolved)["ticksize"].asDouble();
}

std::string symbol_parser_t::get_commission_mode(const std::string& symbol)
{
    return _get_symbol_json(symbol)["mode"].asString();
}

double symbol_parser_t::get_commission_rate(const std::string& symbol)
{
    return _get_symbol_json(symbol)["commission"].asDouble();
}

bool symbol_parser_t::has_max_price(const std::string& symbol)
{
    return _get_symbol_json(symbol).isMember(_MAX_PRICE);
}

double symbol_parser_t::get_max_price(const std::string& symbol)
{
    if (has_max_price(symbol))
    {
        return _get_symbol_json(symbol)["max_price"].asDouble();
    }
    else
    {
        return NAN;
    }
}

bool symbol_parser_t::has_min_price(const std::string& symbol)
{
    return _get_symbol_json(symbol).isMember(_MIN_PRICE);
}

double symbol_parser_t::get_min_price(const std::string& symbol)
{
    if (has_min_price(symbol))
    {
        return _get_symbol_json(symbol)["min_price"].asDouble();
    }
    else
    {
        return NAN;
    }
}
