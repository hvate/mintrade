/* 2017 Ping Xu
 * All rights reserved.
 */
#include "symbol_parser_t.h"
#include "../conf/conf_t.h"
#include <cassert>
#include <cmath>

using namespace ploutus::utils;
using ploutus::conf::conf_t;
using std::string;

static const conf_t::json_t & _get_symbol_json(const std::string & symbol)
{
    return conf_t::get("symbol")[symbol];
}

static const char * const _MAX_PRICE = "max_price";
static const char * const _MIN_PRICE = "min_price";

std::string symbol_parser_t::get_contract(const std::string & symbol)
{
    return _get_symbol_json(symbol)["contract"].asString();
}

std::string symbol_parser_t::get_symbol(const std::string & contract)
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


bool symbol_parser_t::has_contract(const std::string & symbol)
{
    return _get_symbol_json(symbol).isMember("contract");
}

double symbol_parser_t::get_multiplier(const std::string & symbol)
{
    if (has_contract(symbol))
    {
        return _get_symbol_json(symbol)["multiplier"].asDouble();
    }
    else
    {
        return get_multiplier(get_symbol(symbol));
    }
}

double symbol_parser_t::get_ticksize(const std::string & symbol)
{
    if (has_contract(symbol))
    {
        return _get_symbol_json(symbol)["ticksize"].asDouble();
    }
    else
    {
        return get_ticksize(get_symbol(symbol));
    }
}

std::string symbol_parser_t::get_commission_mode(const std::string & symbol)
{
    return _get_symbol_json(symbol)["mode"].asString();
}

double symbol_parser_t::get_commission_rate(const std::string & symbol)
{
    return _get_symbol_json(symbol)["commission"].asDouble();
}

bool symbol_parser_t::has_max_price(const std::string & symbol)
{
    return _get_symbol_json(symbol).isMember(_MAX_PRICE);
}

double symbol_parser_t::get_max_price(const std::string & symbol)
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

bool symbol_parser_t::has_min_price(const std::string & symbol)
{
    return _get_symbol_json(symbol).isMember(_MIN_PRICE);
}

double symbol_parser_t::get_min_price(const std::string & symbol)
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
