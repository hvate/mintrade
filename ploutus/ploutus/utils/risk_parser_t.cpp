/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Ping Xu
 */

#include "risk_parser_t.h"
#include "../conf/conf_t.h"
#include <cassert>
#include <vector>
#include <mutex>

using namespace ploutus::utils;
using ploutus::conf::conf_t;
using std::string;
using std::map;
using std::pair;
using std::vector;

static const conf_t::json_t & _get_risk_json(const std::string & param)
{
    return conf_t::get("risk")[param];
}

double risk_parser_t::get_double_param(const std::string & param)
{
    return _get_risk_json(param).asDouble();
}

int risk_parser_t::get_int_param(const std::string & param)
{
    return _get_risk_json(param).asInt();
}

uint64_t risk_parser_t::get_uint64_param(const std::string & param)
{
    return _get_risk_json(param).asUInt64();
}

std::string risk_parser_t::get_string_param(const std::string & param)
{
    return _get_risk_json(param).asString();
}


std::map<std::string, double> risk_parser_t::get_map_param(const std::string & param)
{
    std::map<std::string, double> result;
    auto & json = _get_risk_json(param);
    auto members = json.getMemberNames();
    for (auto it = members.begin(); it != members.end(); ++it)
    {
        result[*it] = json[*it].asDouble();
    }
    return result;
}


