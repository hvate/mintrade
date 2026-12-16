/*
 * 2026 Hvate
 * All rights reserved.
 *
 * data_analyzer_t 实现 — 加载行情文件、剔除配置不全的合约、逐笔更新统计和窗口数据。
 */

#include "data_analyzer_t.h"
#include "symbol_parser_t.h"

#include <boost/filesystem.hpp>
#include <boost/endian/conversion.hpp>

using namespace ploutus::utils;
using ploutus::os::ifstream;
using ploutus::time::clock_range_t;
using ploutus::utils::symbol_parser_t;
using ploutus::protobuf::market_data_t;
using ploutus::signal::algorithm::datum_t;

using boost::filesystem::path;
using boost::endian::little_to_native_inplace;

static const char* const k_log_tag = "[data_analyzer]";

data_analyzer_t::data_analyzer_t(const std::string& filename, const std::string& stime, const std::string& etime)
  : clock_range_(clock_range_t(stime, etime))
{
    reset(filename, stime, etime);
}

data_analyzer_t::~data_analyzer_t()
{
    free_datum_maps();
}

void data_analyzer_t::free_datum_maps()
{
    for (auto& p : raw10_)    delete p.second;
    for (auto& p : raw60_)    delete p.second;
    for (auto& p : raw120_)   delete p.second;
    for (auto& p : delta10_)  delete p.second;
    for (auto& p : delta60_)  delete p.second;
    for (auto& p : delta120_) delete p.second;
    
    raw10_.clear();    
    raw60_.clear();    
    raw120_.clear();
    delta10_.clear();  
    delta60_.clear();  
    delta120_.clear();
}

bool data_analyzer_t::reset(const std::string& filename, const std::string& stime, const std::string& etime)
{
    PLOUTUS_LOGD("{} is loading {}", k_log_tag, filename);

    clock_range_.set_range(stime, etime);
    current_input_ = filename;

    // 释放上一轮 datum_t* 原始指针，防止重复 reset 时泄漏
    free_datum_maps();

    path filepath(filename);
    ifs_.reset(new ifstream(filepath.string(), ifstream::binary));

    good_contract_.clear();
    bad_contract_.clear();
    stat_.clear();
    prev_mkt_data_.clear();
    
    market_data_t md;
    std::string data;
    uint32_t size = 0;

    while(ifs_->read((char*)&size, sizeof(size)))
    {
        little_to_native_inplace(size);
        data.resize(size);
        ifs_->read(&data[0], size);
        md.ParseFromString(data);

        std::string contract = md.contract();
        uint64_t timestamp = md.timestamps().exchange();
        
        if (!clock_range_.is_within(timestamp)) continue;

        if (check_contract(contract, md)) continue;

        datum_t<>::data_t data = { timestamp, md.lastprice() };
        raw10_[contract]->add(data);
        raw60_[contract]->add(data);
        raw120_[contract]->add(data);
        PLOUTUS_LOGD("[data_analyzer] raw add contract {} last {}", contract, md.lastprice());
        
        if (raw10_[contract]->is_ready())
        {
            datum_t<>::data_t delta10 = {timestamp, raw10_[contract]->back().val-raw10_[contract]->front().val};
            delta10_[contract]->add(delta10);
            
            PLOUTUS_LOGD("[data_analyzer] contract {} front {} back {} delta {}",
                contract, raw10_[contract]->front().val,
                raw10_[contract]->back().val, delta10_[contract]->back().val);
        }

        if (raw60_[contract]->is_ready())
        {
            datum_t<>::data_t delta60 = {timestamp, raw60_[contract]->back().val-raw60_[contract]->front().val};
            delta60_[contract]->add(delta60);
        }

        if (raw120_[contract]->is_ready())
        {
            datum_t<>::data_t delta120 = {timestamp, raw120_[contract]->back().val-raw120_[contract]->front().val};
            delta120_[contract]->add(delta120);
        }

        if (prev_mkt_data_.find(contract)!=prev_mkt_data_.end()) update_stat(contract, prev_mkt_data_[contract], md);
        prev_mkt_data_[md.contract()] = md;
    }

    PLOUTUS_LOGD("{} good_contract {} bad_contract {}", k_log_tag, good_contract_.size(), bad_contract_.size());

    for (auto it : stat_)
    {
        double ticksize = good_contract_[it.first].ticksize;
        PLOUTUS_LOGI("[data_analyzer] symbol {} contract {} ticksize {} buy {} sell {} max {}",
            symbol_parser_t::get_symbol(it.first), it.first, ticksize,
            it.second.count_slippage ? double(it.second.total_b_slippage/it.second.count_slippage) : 0.0,
            it.second.count_slippage ? double(it.second.total_s_slippage/it.second.count_slippage) : 0.0,
            it.second.count_slippage ? double(it.second.total_m_slippage/it.second.count_slippage) : 0.0);
    }

    for (auto it : stat_)
    {
        double ticksize = good_contract_[it.first].ticksize;
        PLOUTUS_LOGI("[data_analyzer] symbol {} contract {} ticksize {} delta_10_mean {} "
            "delta_10_std {} delta_60_mean {} delta_60_std {} delta_120_mean {} delta_120_std {}",
            symbol_parser_t::get_symbol(it.first), it.first, ticksize,
            ticksize ? delta10_[it.first]->get_mean()/ticksize : 0.0,
            ticksize ? delta10_[it.first]->get_sample_standard_deviation()/ticksize : 0.0,
            ticksize ? delta60_[it.first]->get_mean()/ticksize : 0.0 ,
            ticksize ? delta60_[it.first]->get_sample_standard_deviation()/ticksize : 0.0,
            ticksize ? delta120_[it.first]->get_mean()/ticksize : 0.0,
            ticksize ? delta120_[it.first]->get_sample_standard_deviation()/ticksize : 0.0);
    }
    return true;
}

bool data_analyzer_t::check_contract(const std::string& contract, const market_data_t& md)
{
    if (bad_contract_.find(contract) != bad_contract_.end()) return true;

    if (good_contract_.find(contract) != good_contract_.end()) return false;

    
    if (symbol_parser_t::get_symbol(contract) == "")
    {
        PLOUTUS_LOGD("[data_analyzer] contract {} cannot find ticksize", contract);
        bad_contract_.insert(contract);
        return true;
    }

    double ticksize = symbol_parser_t::get_ticksize(contract);
    good_contract_[contract] = {ticksize};
    stat_[contract] = {0.0, 0.0, 0.0, 0, 0, 0};

    raw10_[contract] = new datum_t<>(10, 1);
    raw60_[contract] = new datum_t<>(60, 1);
    raw120_[contract] = new datum_t<>(120, 1);
    delta10_[contract] = new datum_t<>(100000, 1);
    delta60_[contract] = new datum_t<>(100000, 1);
    delta120_[contract] = new datum_t<>(100000, 1);
    return false;
}

void data_analyzer_t::update_stat(const std::string& contract, const market_data_t& prev, const market_data_t& curr)
{
    double bp1 = prev.bid(0).price();
    double ap1 = prev.ask(0).price();
    int    bv1 = prev.bid(0).volume();
    int    av1 = prev.ask(0).volume();

    double bp2 = curr.bid(0).price();
    double ap2 = curr.ask(0).price();
    int    bv2 = curr.bid(0).volume();
    int    av2 = curr.ask(0).volume();

    if (bv1 <= 0 || av1 <= 0)
    {
        stat_[contract].count_invalid_md += 1;
    }
    else
    {
        stat_[contract].count_valid_md += 1;
    }
    
    if (bv1 <= 0 || av1 <= 0 || bv2 <= 0 || av2 <= 0) return;

    if (prev.timestamps().exchange() < curr.timestamps().exchange()-500000000) return;

    double ticksize = good_contract_[contract].ticksize;
    double b_slippage = std::max(ap2-ap1, 0.0)/ticksize;
    double s_slippage = std::max(bp1-bp2, 0.0)/ticksize;

    stat_[contract].total_b_slippage += b_slippage;
    stat_[contract].total_s_slippage += s_slippage;
    stat_[contract].total_m_slippage += std::max(b_slippage, s_slippage);
    stat_[contract].count_slippage += 1;
}

void data_analyzer_t::print_md_stat()
{
    for (auto& it : stat_)
    {
        PLOUTUS_LOGI("[data_analyzer] contract {} valid_md {} invalid_md {}", it.first, it.second.count_valid_md, it.second.count_invalid_md);
    }
}

double data_analyzer_t::get_delta_mean(const std::string& symbol, int len)
{
    double ticksize;
    std::string contract;

    if (symbol_parser_t::has_contract(symbol))
    {
        contract = symbol_parser_t::get_contract(symbol);
        ticksize = good_contract_[contract].ticksize;
    }
    else
    {
        return NAN;
    }

    if (len == 10)
    {
        return delta10_[contract]->get_mean()/ticksize;
    }
    else if (len == 60)
    {
        return delta60_[contract]->get_mean()/ticksize;
    }
    else if (len == 120)
    {
        return delta120_[contract]->get_mean()/ticksize;
    }
    else
    {
        return NAN;
    }
}

double data_analyzer_t::get_delta_std(const std::string& symbol, int len)
{
    double ticksize;
    std::string contract;
    if (symbol_parser_t::has_contract(symbol))
    {
        contract = symbol_parser_t::get_contract(symbol);
        ticksize = good_contract_[contract].ticksize;
    }
    else
    {
        return NAN;
    }

    if (len == 10)
    {
        return delta10_[contract]->get_sample_standard_deviation()/ticksize;
    }
    else if (len == 60)
    {
        return delta60_[contract]->get_sample_standard_deviation()/ticksize;
    }
    else if (len == 120)
    {
        return delta120_[contract]->get_sample_standard_deviation()/ticksize;
    }
    else
    {
        return NAN;
    }
}

double data_analyzer_t::get_slippage(const std::string& symbol)
{
    std::string contract;
    if (symbol_parser_t::has_contract(symbol))
    {
        contract = symbol_parser_t::get_contract(symbol);
    }
    else
    {
        contract = symbol;
    }

    if (stat_.find(contract) == stat_.end()) return NAN;
    return stat_[contract].count_slippage ? 
        stat_[contract].total_m_slippage/stat_[contract].count_slippage : NAN;
}

double data_analyzer_t::get_buy_slippage(const std::string& symbol)
{
    std::string contract;
    if (symbol_parser_t::has_contract(symbol))
    {
        contract = symbol_parser_t::get_contract(symbol);
    }
    else
    {
        contract = symbol;
    }

    if (stat_.find(contract) == stat_.end()) return NAN;
    return stat_[contract].count_slippage ? 
        stat_[contract].total_b_slippage/stat_[contract].count_slippage : NAN;
}

double data_analyzer_t::get_sell_slippage(const std::string& symbol)
{
    std::string contract;
    if (symbol_parser_t::has_contract(symbol))
    {
        contract = symbol_parser_t::get_contract(symbol);
    }
    else
    {
        contract = symbol;
    }

    if (stat_.find(contract) == stat_.end()) return NAN;
    return stat_[contract].count_slippage ? stat_[contract].total_s_slippage/stat_[contract].count_slippage : NAN;
}
