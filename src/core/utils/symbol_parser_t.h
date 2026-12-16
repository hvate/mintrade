/*
 * 2026 Hvate
 * All rights reserved.
 *
 * symbol_parser_t — 读 symbol 配置：品种代号与合约互查，取最小变动价位、合约乘数、价格上下限、手续费率与收费方式。
 */
#ifndef __PLOUTUS_UTILS_SYMBOL_PARSER_T__
#define __PLOUTUS_UTILS_SYMBOL_PARSER_T__

#include <string>

namespace ploutus
{
    namespace utils
    {
        class symbol_parser_t
        {
            public:
                static bool has_contract(const std::string& symbol);
                static bool has_max_price(const std::string& symbol);
                static bool has_min_price(const std::string& symbol);
                static double get_ticksize(const std::string& symbol);
                static double get_max_price(const std::string& symbol);
                static double get_min_price(const std::string& symbol);
                static double get_multiplier(const std::string& symbol);
                static std::string get_contract(const std::string& symbol);
                static std::string get_symbol(const std::string& contract);
                static double get_commission_rate(const std::string& symbol);
                static std::string get_commission_mode(const std::string& symbol);
        };
    }
}

#endif
