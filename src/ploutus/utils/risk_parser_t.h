/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Ping Xu
 */

#ifndef __PLOUTUS_UTILS_RISK_PARSER_T__
#define __PLOUTUS_UTILS_RISK_PARSER_T__

#include <map>
#include <string>

namespace ploutus
{
    namespace utils
    {
        class risk_parser_t
        {
        public:
            static double get_double_param(const std::string & param);
            static int get_int_param(const std::string & param);
            static std::string get_string_param(const std::string & param);
            static uint64_t get_uint64_param(const std::string & param);
            static std::map<std::string, double> get_map_param(const std::string & param);
        };
    }
}

#endif
