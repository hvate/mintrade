/*
 * 2026 Hvate
 * All rights reserved.
 *
 * signal_dumper_t 实现 — run 循环至 clock_range_ 结束，update_signals 按合约批量写 storage。
 */

#include "signal_dumper_t.h"
#include "ploutus/time/calendar_time_t.h"
#include "ploutus/utils/signal_parser_t.h"
#include "ploutus/utils/symbol_parser_t.h"

using boost::filesystem::path;
using namespace ploutus::pricer::strategy;

using ploutus::i::sender_i;
using ploutus::protobuf::msg_t;
using ploutus::signal::signal_t;
using ploutus::time::clock_range_t;
using ploutus::protobuf::storage_t;
using ploutus::types::market_data_t;
using ploutus::utils::signal_parser_t;
using ploutus::utils::symbol_parser_t;
using ploutus::protobuf::market_update_t;

signal_dumper_t::signal_dumper_t(std::shared_ptr<sender_i> signal_server, const std::string& stime, const std::string& etime, const std::string& output_filename)
  : subscriber_t(signal_server),
    count_(0)
{
    path output_filepath(output_filename);
    clock_range_ = clock_range_t(stime, etime);
    storage_ = std::shared_ptr<storage_t>(new storage_t(output_filepath));
}

std::shared_ptr<signal_dumper_t> signal_dumper_t::new_signal_dumper(std::shared_ptr<sender_i> signal_server, const std::string& stime, const std::string& etime, const std::string& output_filename)
{
    auto dumper = std::shared_ptr<signal_dumper_t>(new signal_dumper_t(signal_server, stime, etime, output_filename));
    return dumper;
}

signal_dumper_t::~signal_dumper_t()
{
}

void signal_dumper_t::connect(const std::string& symbol, const std::string& signal)
{
    std::string contract = symbol_parser_t::get_contract(symbol);
    if (contract2signals_.find(contract) == contract2signals_.end())
    {
        std::vector<std::string> related_signal;
        related_signal.push_back(signal);
        contract2signals_[contract] = related_signal;
        PLOUTUS_LOGD("[signal_dumper] new connect {}->{}", contract, signal);
    }
    else
    {
        contract2signals_[contract].push_back(signal);
        PLOUTUS_LOGD("[signal_dumper] add connect {}->{}", contract, signal);
    }
}

void signal_dumper_t::run()
{
    std::vector<std::string> signals = signal_parser_t::get_all_signals();
    PLOUTUS_LOGI("[signal_dumper] find {} signals", signals.size());

    int n_signal = 0;
    for(auto it : signals)
    {
        if (!signal_parser_t::is_valid(it))
        {
            PLOUTUS_LOGW("[signal_dumper] {} is not a valid signal", it);
            continue;
        }

        connect(signal_parser_t::get_port(it), it);
        if (signal_parser_t::has_dep(it)) connect(signal_parser_t::get_dep(it), it);
        
        PLOUTUS_LOGI("[signal_dumper] subscribe signal {}", it);
        subscribe_signal(it, shared_from_this());
        n_signal++;

        PLOUTUS_LOGI("[signal_dumper] subscribe symbol {}", signal_parser_t::get_port(it));
        subscribe_symbol(signal_parser_t::get_port(it), shared_from_this());

        if (signal_parser_t::has_dep(it))
        {
            PLOUTUS_LOGI("[signal_dumper] subscribe symbol {}", signal_parser_t::get_dep(it));
            subscribe_symbol(signal_parser_t::get_dep(it), shared_from_this());
        }
    }

    PLOUTUS_LOGI("[signal_dumper] subscribe {} signals and {} symbols", n_signal, contract2signals_.size());
}

void signal_dumper_t::recv(const msg_t& msg)
{
    switch (msg.type)
    {
        case msg_t::ACK_SIG:
        {
            auto signal = static_cast<signal_t*>(msg.buf);
            if (signal->is_accept)
            {
                // 只记指针，不写：因子缓冲由 Ss 的因子线程写，订阅时新建，时间本来就是 0
                signals_[signal->name] = signal;
            }

            PLOUTUS_LOGI("[signal_dumper] subscribed signal {} {} total {}", signal->name, signal->is_accept ? " successfully" : " failed", signals_.size());
            return;
        }

        case msg_t::ACK_MKT:
        {
            auto md = static_cast<market_data_t*>(msg.buf);
            if (md->is_accept)
            {
                contract2md_[md->contract] = md;
                contract2lastupdate_[md->contract] = 0L;
                PLOUTUS_LOGI("[signal_dumper] subscribe market data {} successfully total {}", md->contract, contract2md_.size());
            }
            else
            {
                PLOUTUS_LOGE("[signal_dumper] cannot subscribe market data {}", md->contract);
            }
            return;
        }

        case msg_t::PUB_SIG:
            update_signals();
            break;

        case msg_t::PUB_MKT:
            // 行情已由 md_cacher 写进共享的行情缓存，这里不用处理
            break;

        default:
            PLOUTUS_LOGE("[signal_dumper] unexpected msg type");
            return;
    }
}

void signal_dumper_t::update_signals()
{
    std::string contract;
    for (auto& it : contract2md_)
    {
        if (clock_range_.is_after(it.second->timestamps.exchange)) continue;

        if (it.second->timestamps.exchange > contract2lastupdate_[it.first])
        {
            PLOUTUS_LOGD("[signal_dumper] update contract {} old {} new {}", it.first, contract2lastupdate_[it.first], ((it.second)->timestamps).exchange);
            contract = it.first;
            contract2lastupdate_[it.first] = it.second->timestamps.exchange;
            break;
        }
    }

    if (contract == "") return;

    // 落盘的是整条 tick：从共享行情取一致快照，避免各字段来自不同 tick
    const auto& shared_md = *contract2md_[contract];
    const auto md = shared_md.snapshot();
    market_update_t market_update;
    auto ptr_md = market_update.mutable_market_data();
    ptr_md->set_volume(md.volume);
    ptr_md->set_contract(shared_md.contract);
    ptr_md->set_turnover(md.turnover);
    ptr_md->set_lastprice(md.lastprice);
    ptr_md->set_openinterest(md.openinterest);
    ptr_md->mutable_timestamps()->set_exchange(md.timestamps.exchange);
    ptr_md->mutable_timestamps()->set_dataserver(md.timestamps.dataserver);

    if (md.max_price > 0) ptr_md->set_max_price(md.max_price);

    if (md.min_price > 0) ptr_md->set_min_price(md.min_price);

    auto ask = ptr_md->add_ask();
    ask->set_price(md.ask[0].price);
    ask->set_volume(md.ask[0].volume);
    auto bid = ptr_md->add_bid();
    bid->set_price(md.bid[0].price);
    bid->set_volume(md.bid[0].volume);
    
    for (auto& it : contract2signals_[contract])
    {
        // value 与时间戳按同一版本读（Ss 在别的行情线程上写）
        const auto& signal = *signals_[it];
        const auto snapshot = signal.snapshot();
        auto ptr_signal = market_update.add_signals();
        ptr_signal->set_name(signal.name);
        ptr_signal->set_value(snapshot.value);
        ptr_signal->set_time(snapshot.time);
        ptr_signal->set_local_time(snapshot.local_time);
        ptr_signal->set_contract(signal.contract);
        ptr_signal->set_is_ready(true);
    }
    
    count_++;
    if ((count_ % 1000) == 0)
    {
        PLOUTUS_LOGI("[signal_dumper] {} lines have been processed", count_);
    }

    PLOUTUS_LOGD("[signal_dumper] market_update contract {} signal size {}", market_update.market_data().contract(), market_update.signals_size());
    storage_->append(market_update);

    if (contract2count_.find(contract) == contract2count_.end())
    {
        contract2count_[contract] = 1;
    }
    else
    {
        contract2count_[contract] = contract2count_[contract] + 1;
    }
}

void signal_dumper_t::print_stat()
{
    PLOUTUS_LOGE("[signal_dumper] num of contract {}", contract2count_.size());
    for (auto& it : contract2count_)
    {
        PLOUTUS_LOGE("[signal_dumper] contract {} count {}", it.first, it.second);
    }
}
