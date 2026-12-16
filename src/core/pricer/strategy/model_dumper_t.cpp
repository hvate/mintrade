/*
 * 2026 Hvate
 * All rights reserved.
 *
 * model_dumper_t 实现 — recv 路由 MKT/SIG 更新，update_md/update_signals 写入 storage_t 行。
 */

#include "utils.h"
#include "model_dumper_t.h"
#include "ploutus/utils/signal_parser_t.h"
#include "ploutus/utils/symbol_parser_t.h"
#include "ploutus/utils/strategy_parser_t.h"

using boost::filesystem::path;
using namespace ploutus::pricer::strategy;

using ploutus::i::sender_i;
using ploutus::protobuf::msg_t;
using ploutus::signal::signal_t;
using ploutus::time::clock_range_t;
using ploutus::protobuf::storage_t;
using ploutus::time::nano_to_string;
using ploutus::types::market_data_t;
using ploutus::utils::symbol_parser_t;
using ploutus::utils::strategy_parser_t;
using ploutus::protobuf::signal_update_t;

model_dumper_t::model_dumper_t(std::shared_ptr<sender_i> signal_server, const std::string& output_filename)
  : subscriber_t(signal_server)
{
    path output_filepath(output_filename);
    storage_ = std::shared_ptr<storage_t>(new storage_t(output_filepath));
    clock_range_ = clock_range_t("09:00:00", "15:00:00");
}

std::shared_ptr<model_dumper_t> model_dumper_t::new_model_dumper(std::shared_ptr<sender_i> signal_server, const std::string& output_filename)
{
    auto dumper = std::shared_ptr<model_dumper_t>(new model_dumper_t(signal_server, output_filename));
    return dumper;
}

model_dumper_t::~model_dumper_t()
{
}

void model_dumper_t::run()
{
    std::vector<std::string> models = strategy_parser_t::get_all_strategy();
    PLOUTUS_LOGI("[model_dumper] find {} models", models.size());
    std::string symbol;
    std::map<std::string, double> signals;
    std::map<std::string, bool> subscribed;

    for(auto model : models)
    {
        signals = strategy_parser_t::get_map_param(model, "signals");
        symbol = strategy_parser_t::get_string_param(model, "symbol");
        if (strategy_parser_t::has_param(model, "model_type"))
        {
            model2type_[model] = ((strategy_parser_t::get_string_param(model, "model_type")) == "return");
        }
        else
        {
            PLOUTUS_LOGE("[model_dumper] model {} has NO model type", model);
            model2type_[model] = false;
        }
        // 字段依次为：lastupdate、md_time、local_time、signal_value、raw_value、mid_px
        last_signals_[model] = {0L, 0L, 0L, NAN, NAN, NAN};
        cmpl_signals_[model] = {0L, 0L, 0L, NAN, NAN, NAN};
        model2ticksize_[model] = symbol_parser_t::get_ticksize(symbol);
        model2contract_[model] = symbol_parser_t::get_contract(symbol);
    }

    for (auto model : models)
    {
        signals = strategy_parser_t::get_map_param(model, "signals");
        symbol = strategy_parser_t::get_string_param(model, "symbol");
        for (auto signal : signals)
        {
            PLOUTUS_LOGI("[model_dumper] model {} signal {} coeff {}", model, signal.first, signal.second);
            model2signals_[model].push_back(signal.first);
            coeffmap_[model][signal.first] = signal.second;
            
            PLOUTUS_LOGI("[model_dumper] subscribe signal {}", signal.first);
            if (subscribed.find(signal.first) == subscribed.end())
            {
                subscribe_signal(signal.first, shared_from_this());
                subscribed[signal.first] = true;
            }
        }
        PLOUTUS_LOGI("[model_dumper] subscribe symbol {}", symbol);

        if (subscribed.find(symbol) == subscribed.end())
        {
            subscribe_symbol(symbol, shared_from_this());
            subscribed[symbol] = true;
        }

        PLOUTUS_LOGW("[model_dumper] model {} has {} signals symbol {} contract {} ticksize {}", model, signals.size(), symbol, model2contract_[model], model2ticksize_[model]);
    }
    PLOUTUS_LOGW("[model_dumper] model dumper find {} models and subscribed {} signals and symbols", models.size(), subscribed.size());
}

// ACK_SIG / ACK_MKT 只记下 Ss 给的缓冲，不往里写：缓冲由 Ss 的行情 / 因子线程写入，
// 订阅时新建，时间戳本来就是 0；收到重复的 ACK（如行情断线重订）时也不该把已有时间清掉。
void model_dumper_t::recv(const msg_t& msg)
{
    switch (msg.type)
    {
        case msg_t::ACK_SIG:
        {
            auto signal = static_cast<signal_t*>(msg.buf);
            if (signal->is_accept) signals_[signal->name] = signal;
            PLOUTUS_LOGI("[model_dumper] subscribed signal {} {} total {}",
                signal->name, signal->is_accept ? " successfully" : " failed", signals_.size());

            return;
        }

        case msg_t::ACK_MKT:
        {
            auto md = static_cast<market_data_t*>(msg.buf);
            if (md->is_accept)
            {
                for (auto& it : model2contract_)
                {
                    if (md->contract == it.second)
                    {
                        model2md_[it.first] = md;
                        PLOUTUS_LOGI("[model_dumper] model {} subscribed mkt contract {}", it.first, it.second);
                    }
                }
            }
            else
            {
                PLOUTUS_LOGE("[model_dumper] cannot subscribe market data {}", md->contract);
            }
            return;
        }

        case msg_t::PUB_SIG:
            for (auto& it : model2signals_)
            {
                update_signals(it.first);
            }
            break;

        case msg_t::PUB_MKT:
            for (auto& it : model2signals_)
            {
                update_md(it.first);
            }
            break;

        default:
            PLOUTUS_LOGE("[model_dumper] unexpected msg type");
            return;
    }
}

void model_dumper_t::update_signals(const std::string& model)
{
    double val = 0;
    std::string all_signals = "";
    std::string updated_signals = "";

    uint64_t last = 0L;
    ploutus::types::market_data_t* md = model2md_[model];
    std::map<std::string, double> coeff = coeffmap_[model];

    for (auto& it : model2signals_[model])
    {
        // value 与时间戳按同一版本读（Ss 在别的行情线程上写）
        const auto& name = signals_[it]->name;
        const auto snapshot = signals_[it]->snapshot();
        if (snapshot.time > last)
        {
            last = snapshot.time;
            updated_signals = "";
        }

        if (snapshot.time == last) updated_signals += (updated_signals == "" ? "" : ", ") + name + ": " + std::to_string(snapshot.value);

        val += coeff[name] * snapshot.value;
        all_signals += (all_signals == "" ? "" : ", ") + name + ": " + std::to_string(coeff[name] * snapshot.value);
    }
    PLOUTUS_LOGD("[model_dumper] model {} [received_signal] timestamp_market={} "
        "timestamp_signal={} signals: {{{}}} [signals]: signal_val={} {{{}}}",
        model, nano_to_string(uint64_t(md->timestamps.exchange)), last, updated_signals, val, all_signals);

    if (last > last_signals_[model].lastupdate) copy_signal(last_signals_[model], cmpl_signals_[model]);
    last_signals_[model].lastupdate = last;
    // 时间戳与中间价要来自同一条 tick
    const auto snapshot = md->snapshot();
    last_signals_[model].md_time = snapshot.timestamps.exchange;
    last_signals_[model].mid_px = get_mid_px(snapshot);

    if (model2type_[model])
    {
        last_signals_[model].signal_value = ((exp(val/1000.0)-1)*last_signals_[model].mid_px) / model2ticksize_[model];
    }
    else
    {
        last_signals_[model].signal_value = val;
    }
    last_signals_[model].raw_value = val;
    PLOUTUS_LOGD("[model_dumper] model {} [last_signal] timestamp={} signal_val={} raw_val={} px_time={} mid_px={}",
        model, nano_to_string(last_signals_[model].lastupdate), last_signals_[model].signal_value,
        last_signals_[model].raw_value, nano_to_string(last_signals_[model].md_time), last_signals_[model].mid_px);
}

void model_dumper_t::copy_signal(signal_stat_t& from, signal_stat_t& to)
{
    PLOUTUS_LOGD("[model_dumper][cmpl_signal] time {}->{} val {}->{} mid_px {}->{}",
        nano_to_string(to.lastupdate), nano_to_string(from.lastupdate),
        to.signal_value, from.signal_value, to.mid_px, from.mid_px);
    
    to.lastupdate = from.lastupdate;
    to.signal_value = from.signal_value;
    to.raw_value = from.raw_value;
    to.md_time = from.md_time;
    to.mid_px = from.mid_px;
}

void model_dumper_t::update_md(const std::string& model)
{
    const auto md = model2md_[model]->snapshot();
    uint64_t timestamp = md.timestamps.exchange;
    if (timestamp > last_signals_[model].lastupdate)
    {
        PLOUTUS_LOGD("[model_dumper][mkt_data] copy_signal here");
        copy_signal(last_signals_[model], cmpl_signals_[model]);
    }

    PLOUTUS_LOGD("[model_dumper][mkt_data] write signals here");
    signal_update_t update;
    update.set_model(model);
    update.set_contract(model2contract_[model]);
    update.set_timestamp(nano_to_string(timestamp));
    update.set_signal_value(cmpl_signals_[model].signal_value);
    update.set_lastprice(md.lastprice);
    PLOUTUS_LOGD("[model_dumper][signal_update] model {} contract {} time {} sig {} lastprice {}",
        update.model(), update.contract(), update.timestamp(), update.signal_value(), update.lastprice());
    storage_->append(update);
}

