/*
 * 2026 Hvate
 * All rights reserved.
 *
 * symbol_parser_t 实现 — 各字段的读取，查不到的价格上下限返回 NAN。
 */

#include "conf/conf_t.h"
#include "symbol_parser_t.h"

#include <math.h>

using ploutus::conf::conf_t;
using namespace ploutus::utils;
namespace json = ploutus::json;

static const char* const _MAX_PRICE = "max_price";
static const char* const _MIN_PRICE = "min_price";

static json::result_t _get_symbol_json(const std::string& symbol)
{
    return conf_t::get("symbol")[symbol];
}

std::string symbol_parser_t::get_contract(const std::string& symbol)
{
    return json::as_string(_get_symbol_json(symbol)["contract"]);
}

std::string symbol_parser_t::get_symbol(const std::string& contract)
{
    for (const auto& symbol : json::member_names(conf_t::json_t(conf_t::get("symbol"))))
    {
        if (get_contract(symbol)==contract) return symbol;
    }
    return "";
}

bool symbol_parser_t::has_contract(const std::string& symbol)
{
    return json::has(_get_symbol_json(symbol), "contract");
}

// symbol 与 contract 都是一维映射，最多反查一次，不递归（get_symbol 查不到时返回 ""）。
// 调用方查不到返回 NAN，与 get_max_price/get_min_price 的约定一致。
static std::string resolve_symbol(const std::string& symbol_or_contract)
{
    if (symbol_parser_t::has_contract(symbol_or_contract)) return symbol_or_contract;
    return symbol_parser_t::get_symbol(symbol_or_contract);
}

double symbol_parser_t::get_multiplier(const std::string& symbol)
{
    const std::string resolved = resolve_symbol(symbol);
    if (resolved.empty() || !has_contract(resolved)) return NAN;
    return json::as_double(_get_symbol_json(resolved)["multiplier"]);
}

double symbol_parser_t::get_ticksize(const std::string& symbol)
{
    const std::string resolved = resolve_symbol(symbol);
    if (resolved.empty() || !has_contract(resolved)) return NAN;
    return json::as_double(_get_symbol_json(resolved)["ticksize"]);
}

std::string symbol_parser_t::get_commission_mode(const std::string& symbol)
{
    return json::as_string(_get_symbol_json(symbol)["mode"]);
}

double symbol_parser_t::get_commission_rate(const std::string& symbol)
{
    return json::as_double(_get_symbol_json(symbol)["commission"]);
}

bool symbol_parser_t::has_max_price(const std::string& symbol)
{
    return json::has(_get_symbol_json(symbol), _MAX_PRICE);
}

double symbol_parser_t::get_max_price(const std::string& symbol)
{
    if (has_max_price(symbol))
    {
        return json::as_double(_get_symbol_json(symbol)["max_price"]);
    }
    else
    {
        return NAN;
    }
}

bool symbol_parser_t::has_min_price(const std::string& symbol)
{
    return json::has(_get_symbol_json(symbol), _MIN_PRICE);
}

double symbol_parser_t::get_min_price(const std::string& symbol)
{
    if (has_min_price(symbol))
    {
        return json::as_double(_get_symbol_json(symbol)["min_price"]);
    }
    else
    {
        return NAN;
    }
}
