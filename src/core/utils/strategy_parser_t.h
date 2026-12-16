/*
 * 2026 Hvate
 * All rights reserved.
 *
 * strategy_parser_t — 读 strategy 配置：参数先在策略自身找，再按 group 继承链依次找；必需参数缺失时 require_param 抛异常。
 */
#ifndef __PLOUTUS_UTILS_STRATEGY_PARSER_T__
#define __PLOUTUS_UTILS_STRATEGY_PARSER_T__

#include <map>
#include <cstdint>
#include <string>
#include <vector>

namespace ploutus
{
    namespace utils
    {
        class strategy_parser_t
        {
            private:
                static std::vector<std::string> _get_groups(const std::string& strategy);
                static bool _has_inherited(const std::string& strategy, const std::string& param);

            public:
                static std::vector<std::string> get_all_strategy();
                static bool has_param(const std::string& strategy, const std::string& param);
                /*
                 * 启动期必需参数校验：参数须在策略自身或其 group 继承链中存在。
                 * 缺失则记 ERROR 日志（含策略名与参数名）并抛 std::runtime_error，
                 * 发布构建（NDEBUG）下同样生效，避免 assert 被编译掉后带错配置启动。
                 */
                static void require_param(const std::string& strategy, const std::string& param);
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
