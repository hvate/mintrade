/*
 * 2026 Hvate
 * All rights reserved.
 *
 * signal_parser_t — 读 signal 配置：按因子名取端口、合约、窗口长度、计算方式等参数，并做启动校验。
 */
#ifndef __PLOUTUS_UTILS_SIGNAL_PARSER_T__
#define __PLOUTUS_UTILS_SIGNAL_PARSER_T__

#include <map>
#include <vector>
#include <string>

namespace ploutus
{
    namespace utils
    {
        class signal_parser_t
        {
            public:
                static bool is_valid(const std::string& signal);
                static double get_beta(const std::string& signal);
                static std::string get_var(const std::string& signal);
                static std::string get_calc(const std::string& signal);
                static std::string get_pwr(const std::string& signal);
                static std::string get_field(const std::string& signal);
                static std::string get_mode(const std::string& signal);
                static bool has_len(const std::string& signal);
                static int get_len(const std::string& signal);
                static uint64_t get_std(const std::string& signal);
                static std::string get_port(const std::string& signal);
                static bool has_port(const std::string& signal);
                static std::string get_dep(const std::string& signal);
                static bool has_dep(const std::string& signal);
                static std::vector<std::string> get_all_signals();
        };
    }
}

#endif
