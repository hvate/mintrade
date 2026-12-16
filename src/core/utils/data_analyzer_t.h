/*
 * 2026 Hvate
 * All rights reserved.
 *
 * data_analyzer_t — 离线行情统计：读行情文件，在给定时段内按合约统计有效 / 无效行情笔数、买卖滑点，
 * 以及 10 / 60 / 120 笔窗口里价格变动（以最小变动价位计）的均值和标准差。
 */
#ifndef __PLOUTUS_UTILS_DATA_ANALYZER_
#define __PLOUTUS_UTILS_DATA_ANALYZER_

#include "os/fstream.h"
#include "protobuf/market_data_t.pb.h"
#include "ploutus/time/clock_range_t.h"
#include "ploutus/signal/algorithm/datum_t.h"

#include <memory>
#include <unordered_map>
#include <unordered_set>

namespace ploutus
{
    namespace utils
    {
        struct trade_stat_t
        {
            double total_b_slippage;
            double total_s_slippage;
            double total_m_slippage;
            int    count_slippage;
            int    count_valid_md;
            int    count_invalid_md;
        };

        struct contract_t
        {
            double ticksize;
        };

        class data_analyzer_t
        {
            public:
                data_analyzer_t(const std::string& filename, const std::string& stime, const std::string& etime);
                ~data_analyzer_t();

                void print_md_stat();
                double get_slippage(const std::string& symbol);
                double get_buy_slippage(const std::string& symbol);
                double get_sell_slippage(const std::string& symbol);
                double get_delta_std(const std::string& symbol, int len);
                double get_delta_mean(const std::string& symbol, int len);
                bool reset(const std::string& filename, const std::string& stime, const std::string& etime);

            private:
                void free_datum_maps();
                bool check_contract(const std::string& contract, const ploutus::protobuf::market_data_t& md);
                void update_stat(const std::string& contract, const ploutus::protobuf::market_data_t& prev, const ploutus::protobuf::market_data_t& current);
                
            private:
                std::string current_input_;
                std::shared_ptr<os::ifstream> ifs_;
                ploutus::time::clock_range_t clock_range_;
                std::unordered_set<std::string> bad_contract_;
                std::unordered_map<std::string, trade_stat_t> stat_;
                std::unordered_map<std::string, contract_t> good_contract_;
                std::unordered_map<std::string, ploutus::protobuf::market_data_t> prev_mkt_data_;
                std::unordered_map<std::string, ploutus::signal::algorithm::datum_t<>*> raw10_;
                std::unordered_map<std::string, ploutus::signal::algorithm::datum_t<>*> raw60_;
                std::unordered_map<std::string, ploutus::signal::algorithm::datum_t<>*> raw120_;
                std::unordered_map<std::string, ploutus::signal::algorithm::datum_t<>*> delta10_;
                std::unordered_map<std::string, ploutus::signal::algorithm::datum_t<>*> delta60_;
                std::unordered_map<std::string, ploutus::signal::algorithm::datum_t<>*> delta120_;
        };
    }
}

#endif
