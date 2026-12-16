/*
 * 2026 Hvate
 * All rights reserved.
 *
 * conf_parser_t — 按「配置名 / 键 / 参数名」从 conf_t 登记的 JSON 配置里取参数，参数不存在时返回零值或空值。
 */
#ifndef __PLOUTUS_UTILS_CONF_PARSER_T__
#define __PLOUTUS_UTILS_CONF_PARSER_T__

#include <map>
#include <string>
#include <vector>

namespace ploutus
{
    namespace utils
    {
        class conf_parser_t
        {
            public:
                static bool has_param(const std::string& conf, const std::string& key, const std::string& param);
                static int get_int_param(const std::string& conf, const std::string& key, const std::string& param);
                static double get_double_param(const std::string& conf, const std::string& key, const std::string& param);
                static uint64_t get_uint64_param(const std::string& conf, const std::string& key, const std::string& param);
                static std::string get_string_param(const std::string& conf, const std::string& key, const std::string& param);
                static std::vector<std::string> get_vec_param(const std::string& conf, const std::string& key, const std::string& param);
                static std::map<std::string, double> get_map_param(const std::string& conf, const std::string& key, const std::string& param);
        };
    }
}

#endif
