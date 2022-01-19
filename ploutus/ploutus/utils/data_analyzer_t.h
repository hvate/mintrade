/*
 * Copyrights (c) 2017 Ping Xu
 */

#ifndef __PLOUTUS_UTILS_DATA_ANALYZER_
#define __PLOUTUS_UTILS_DATA_ANALYZER_

#include "../os/fstream.h"
#include "../time/clock_range_t.h"
#include "protobuf/market_data_t.pb.h"
#include "../signal/algorithm/datum_t.h"

#include <boost/filesystem/path.hpp>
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
            int count_slippage;
            int count_valid_md;
            int count_invalid_md;
        };

        struct contract_t
        {
            double ticksize;
        };
        class data_analyzer_t
        {
        public:
            data_analyzer_t(
                const std::string & filename,
                const std::string & stime,
                const std::string & etime);
            ~data_analyzer_t();

            bool reset(
                const std::string & filename,
                const std::string & stime,
                const std::string & etime);
            double get_slippage(const std::string & symbol);
            double get_buy_slippage(const std::string & symbol);
            double get_sell_slippage(const std::string & symbol);
            double get_delta_mean(const std::string & symbol, int len);
            double get_delta_std(const std::string & symbol, int len);
            void print_md_stat();
        private:
            bool check_contract(
                const std::string & contract,
                const ploutus::protobuf::market_data_t & md);
            void update_stat(
                const std::string & contract,
                const ploutus::protobuf::market_data_t & prev,
                const ploutus::protobuf::market_data_t & current);
                
        private:
            ploutus::time::clock_range_t clock_range_;
            std::string current_input_;
            std::shared_ptr<os::ifstream> ifs_;
            std::unordered_map<std::string, trade_stat_t> stat_;
            std::unordered_set<std::string> bad_contract_;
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
