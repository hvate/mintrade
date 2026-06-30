/*
 * 2026 Hvate
 * All rights reserved.
 *
 * strategy_parser_t — 解析相关配置/输入文本。
 */
#ifndef __PLOUTUS_UTILS_STRATEGY_PARSER_T__
#define __PLOUTUS_UTILS_STRATEGY_PARSER_T__

#include <map>
#include <string>
#include <vector>

namespace ploutus
{
    namespace utils
    {
        class strategy_parser_t
        {
            public:
                static std::vector<std::string> get_all_strategy();
                static bool has_param(const std::string& strategy, const std::string& param);
                static int get_int_param(const std::string& strategy, const std::string& param);
                static double get_double_param(const std::string& strategy, const std::string& param);
                static uint64_t get_uint64_param(const std::string& strategy, const std::string& param);
                static std::string get_string_param(const std::string& strategy, const std::string& param);
                static std::vector<int64_t> get_int_vec_param(const std::string& strategy, const std::string& param);
                static std::vector<double> get_double_vec_param(const std::string& strategy, const std::string& param);
                static std::vector<std::string> get_str_vec_param(const std::string& strategy, const std::string& param);
                static std::map<std::string, double> get_map_param(const std::string& strategy, const std::string& param);
        };
    }
}

#endif
