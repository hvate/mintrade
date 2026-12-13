/*
 * 2026 Hvate
 * All rights reserved.
 *
 * regression_fast_t 实现 — market_update_replay_t 读 storage update 文件，run 循环 feed strategy_ 直至 force_break 或文件结束。
 */

#include "regression_fast_t.h"
#include "ploutus/time/utils.h"
#include "ploutus/log/logger_t.h"
#include "ploutus/protobuf/storage_t.h"
#include "protobuf/subscription_t.pb.h"
#include "ploutus/trade/trade_server_t.h"
#include "ploutus/utils/symbol_parser_t.h"
#include "ploutus/utils/signal_parser_t.h"

#include <exception>

using namespace ploutus::bridge;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::subscription_t;
using ploutus::protobuf::market_update_t;
using ploutus::protobuf::subscription_signal_t;

using ploutus::time::str2nano;
using ploutus::time::nano_in_day;
using ploutus::utils::symbol_parser_t;
using ploutus::utils::signal_parser_t;

using ploutus::signal::signal_t;
using ploutus::exchange::td_sim_i;
using ploutus::types::market_data_t;
using ploutus::trade::trade_server_t;

using ploutus::os::ifstream;
using boost::filesystem::path;
using ploutus::endian::little_to_native_inplace;

static const uint64_t day_open = str2nano("09:00:00");
static const uint64_t day_close = str2nano("15:00:00");
static const uint64_t night_open = str2nano("21:00:00");
static const uint64_t night_close = nano_in_day(str2nano("02:30:00"));

class regression_fast_t::market_update_replay_t : public i::sender_i
{
    public:
        virtual void send(msg_t& msg, std::shared_ptr<ploutus::i::receptor_i> receptor) final
        {
            if (msg.type == msg_t::SUB_SYM)
            {
                auto& sub_mkt = *static_cast<subscription_t*>(msg.buf);
                PLOUTUS_LOGD("[regression_fast] sub sym {}", sub_mkt.name());

                if (!sub_mkt.is_local())
                {
                    PLOUTUS_LOGW("[regression_fast] reject non-local symbol subscription {}", sub_mkt.name());
                    market_data_t md;
                    md.contract = sub_mkt.name();
                    md.is_accept = false;
                    msg_t ack = { msg_t::ACK_MKT, &md };
                    receptor->recv(ack);
                    return;
                }

                if (!symbol_parser_t::has_contract(sub_mkt.name()))
                {
                    PLOUTUS_LOGW("[regression_fast] reject invalid symbol subscription {}", sub_mkt.name());
                    market_data_t md;
                    md.contract = sub_mkt.name();
                    md.is_accept = false;
                    msg_t ack = { msg_t::ACK_MKT, &md };
                    receptor->recv(ack);
                    return;
                }

                auto contract = symbol_parser_t::get_contract(sub_mkt.name());
                add_md(contract);
                msg_t ack = {msg_t::ACK_MKT, &name2md_[contract]};
                simulated_td_->recv(ack);
                receptor->recv(ack);
            }
            else if (msg.type == msg_t::SUB_SIG)
            {
                auto& sub_sig = *static_cast<subscription_signal_t*>(msg.buf);
                PLOUTUS_LOGD("[regression_fast] sub signal {}", sub_sig.subscription().name());

                if (!sub_sig.is_local())
                {
                    PLOUTUS_LOGW("[regression_fast] reject non-local signal subscription {}", sub_sig.subscription().name());
                    signal_t signal;
                    signal.name = sub_sig.subscription().name();
                    signal.is_accept = false;
                    msg_t ack = { msg_t::ACK_SIG, &signal };
                    receptor->recv(ack);
                    return;
                }

                const auto& name = sub_sig.subscription().name();
                add_signal(name);
                msg_t ack = { msg_t::ACK_SIG, &name2signal_[name] };
                receptor->recv(ack);
            }
            else if (msg.type == msg_t::UNS_SYM)
            {
                PLOUTUS_LOGI("[regression_fast] unsubscribe symbol");
                unsub_symbol = true;
            }
            else if (msg.type == msg_t::UNS_SIG)
            {
                PLOUTUS_LOGI("[regression_fast] unsubscribe signal");
                unsub_signal = true;
            }
            else
            {
                PLOUTUS_UNREACHABLE("regression_fast_t::market_update_replay_t: unexpected msg type {}", msg.type);
            }
        }

        void load(const std::string& filename)
        {
            path filepath(filename);
            input_stream_.reset(new ifstream(filepath.string(), ifstream::binary));
            unsub_symbol = false;
            unsub_signal = false;
        }

        void set_td(std::shared_ptr<ploutus::exchange::td_sim_i> td)
        {
            simulated_td_ = td;
        }

        void check_stat()
        {
            PLOUTUS_LOGD("[regression_fast] related map size {}", related_.size());
            for (auto& it : related_)
            {
                PLOUTUS_LOGD("[regression_fast] related contract {}", it.first);
            }
            
            PLOUTUS_LOGD("[regression_fast] signal map size {}", name2signal_.size());
            for (auto& it : name2signal_)
            {
                PLOUTUS_LOGD("[regression_fast] subscribed signal {}", it.first); 
            }

            PLOUTUS_LOGD("[regression_fast] symbol map size {}", name2md_.size());
            for (auto& it : name2md_)
            {
                PLOUTUS_LOGD("[regression_fast] subscribed symbol {}", it.first);
            }

            if (related_.size()>0)
            {
                unsub_symbol = false;
                unsub_signal = false;
            }
        }

        bool read_next_update(bool& signal_updated, bool& market_updated)
        {
            uint32_t size = 0;
            std::string data;
            ploutus::protobuf::market_update_t market_update;
            if (input_stream_->read((char*)&size, sizeof(size)))
            {
                little_to_native_inplace(size);
                data.resize(size);
                input_stream_->read(&data[0], size);
                market_update.ParseFromString(data);
                update(market_update, signal_updated, market_updated);
                return true;
            }
            return false;
        }

        void update(const market_update_t& update, bool& signal_updated, bool& market_updated)
        {
            std::string contract = update.market_data().contract();
            if (related_.find(contract) == related_.end())
            {
                signal_updated = false;
                market_updated = false;
                return;
            }

            //signal_updated = true;
            //output to buf
            market_update_t market_update;
            auto md = market_update.mutable_market_data();
            md->CopyFrom(update.market_data());

            uint64_t md_time = update.market_data().timestamps().exchange();
            uint64_t local_time = update.market_data().timestamps().dataserver();
            
            if (name2md_.find(contract) != name2md_.end())
            {
                name2md_[contract].volume = update.market_data().volume();
                name2md_[contract].turnover = update.market_data().turnover();
                name2md_[contract].lastprice = update.market_data().lastprice();
                name2md_[contract].openinterest = update.market_data().openinterest();
                name2md_[contract].bid[0].price = update.market_data().bid(0).price();
                name2md_[contract].ask[0].price = update.market_data().ask(0).price();
                name2md_[contract].ask[0].volume = update.market_data().ask(0).volume();
                name2md_[contract].bid[0].volume = update.market_data().bid(0).volume();
                name2md_[contract].timestamps.exchange = update.market_data().timestamps().exchange();
                name2md_[contract].timestamps.dataserver = update.market_data().timestamps().dataserver();

                if (update.market_data().has_max_price())
                {
                    name2md_[contract].max_price = update.market_data().max_price();
                }

                if (update.market_data().has_min_price())
                {
                    name2md_[contract].min_price = update.market_data().min_price();
                }

                if (update.market_data().has_lowest_price())
                {
                    name2md_[contract].lowest_price = update.market_data().lowest_price();
                }

                if (update.market_data().has_highest_price())
                {
                    name2md_[contract].highest_price = update.market_data().highest_price();
                }

                if (update.market_data().has_open_price())
                {
                    name2md_[contract].open_price = update.market_data().open_price();
                }
                market_updated = true;
            }

            for (int i = 0; i < update.signals_size(); i++)
            {
                if (name2signal_.find(update.signals(i).name()) != name2signal_.end())
                {
                    name2signal_[update.signals(i).name()].time = md_time;
                    name2signal_[update.signals(i).name()].local_time = local_time;
                    name2signal_[update.signals(i).name()].value = update.signals(i).value();
                    name2signal_[update.signals(i).name()].contract = update.market_data().contract();
                    
                    auto signal = market_update.add_signals();
                    signal->CopyFrom(update.signals(i));
                    signal_updated = true;
                }
            }

            cached_updates_.push_back(market_update);
            return;
        }

        void restore_cached_update(int idx, bool& market_updated, bool& signal_updated)
        {
            market_updated = false;
            signal_updated = false;
            market_update_t update = cached_updates_.at(idx);
            std::string contract = update.market_data().contract();

            uint64_t md_time = update.market_data().timestamps().exchange();
            uint64_t local_time = update.market_data().timestamps().dataserver();
            
            if (sub_symbol_.find(contract) != sub_symbol_.end())
            {
                name2md_[contract].timestamps.exchange = md_time;
                name2md_[contract].timestamps.dataserver = local_time;
                name2md_[contract].volume = update.market_data().volume();
                name2md_[contract].turnover = update.market_data().turnover();
                name2md_[contract].lastprice = update.market_data().lastprice();
                name2md_[contract].openinterest = update.market_data().openinterest();
                name2md_[contract].bid[0].price = update.market_data().bid(0).price();
                name2md_[contract].ask[0].price = update.market_data().ask(0).price();
                name2md_[contract].bid[0].volume = update.market_data().bid(0).volume();
                name2md_[contract].ask[0].volume = update.market_data().ask(0).volume();

                if (update.market_data().has_max_price())
                {
                    name2md_[contract].max_price = update.market_data().max_price();
                }

                if (update.market_data().has_min_price())
                {
                    name2md_[contract].min_price = update.market_data().min_price();
                }
                market_updated = true;
            }

            for (int i = 0; i < update.signals_size(); i++)
            {
                if (sub_signal_.find(update.signals(i).name()) != sub_signal_.end())
                {
                    name2signal_[update.signals(i).name()].time = md_time;
                    name2signal_[update.signals(i).name()].local_time = local_time;
                    name2signal_[update.signals(i).name()].value = update.signals(i).value();
                    name2signal_[update.signals(i).name()].contract = update.market_data().contract();
                    signal_updated = true;
                }
            }
        }

        void reset()
        {
            for (auto& it : name2signal_)
            {
                it.second.value = NAN;
                it.second.time = 0L;
            }

            for (auto& it : name2md_)
            {
                it.second.timestamps.exchange = 0L;
            }
            unsub_symbol = false;
            unsub_signal = false;
            sub_symbol_.clear();
            sub_signal_.clear();
        }

    private:
        void add_signal(const std::string& name)
        {
            name2signal_[name].time = 0L;
            name2signal_[name].name = name;
            name2signal_[name].value = NAN;
            name2signal_[name].is_accept = true;

            add_related(symbol_parser_t::get_contract(signal_parser_t::get_port(name)));
            if (signal_parser_t::has_dep(name))
            {
                add_related(symbol_parser_t::get_contract(signal_parser_t::get_dep(name)));
            }
            sub_signal_[name] = 1;
        }

        void add_md(const std::string& contract)
        {
            name2md_[contract].contract = contract;
            name2md_[contract].timestamps.exchange = 0L;
            name2md_[contract].is_accept = true;

            add_related(contract);
            sub_symbol_[contract] = 1;
        }

        void add_related(const std::string& contract)
        {
            related_[contract] = 1;
        }

    public:
        bool unsub_symbol;
        bool unsub_signal;
        std::vector<market_update_t> cached_updates_;

    private:
        std::shared_ptr<std::ifstream> input_stream_;
        std::unordered_map<std::string,int> related_;
        std::unordered_map<std::string,int> sub_symbol_;
        std::unordered_map<std::string,int> sub_signal_;
        std::shared_ptr<ploutus::exchange::td_sim_i> simulated_td_;
        std::unordered_map<std::string,signal_t> name2signal_;
        std::unordered_map<std::string,market_data_t> name2md_;
};

regression_fast_t::regression_fast_t(const std::string& update_file, const std::string& tradingday, std::shared_ptr<ploutus::exchange::td_sim_i> td)
  : trading_day_(tradingday), replay_feed_(new market_update_replay_t), simulated_td_(td)
{
    replay_feed_->load(update_file);
    replay_feed_->set_td(simulated_td_);
    PLOUTUS_LOGD("[regression_fast] bridge regreession_fast load update_file {}", update_file);
}

regression_fast_t::~regression_fast_t()
{
    try
    {
        shutdown();
    }
    catch (const std::exception& error)
    {
        PLOUTUS_LOGE("[regression_fast] shutdown in destructor failed error={}", error.what());
    }
}

void regression_fast_t::shutdown()
{
    if (strategy_)
    {
        strategy_->shutdown();
        strategy_.reset();
    }

    if (trade_server_)
    {
        trade_server_->shutdown();
        trade_server_.reset();
    }
}

uint64_t regression_fast_t::run(const std::string& strategy_name, bool force_break)
{
    int count = 0;
    if (replay_feed_->cached_updates_.empty())
    {
        shutdown();
        trade_server_ = trade_server_t::new_trade_server(simulated_td_, true);
        strategy_ = strategy_t::new_strategy(strategy_name, trading_day_, trade_server_, replay_feed_);
        strategy_->start();

        PLOUTUS_LOGW("[regression_fast] before run: bridge regression_fast loading a new file");
        strategy_->show_pnl();
        
        replay_feed_->check_stat();
        bool market_updated = false;
        bool signal_updated = false;

        while (replay_feed_->read_next_update(signal_updated, market_updated))
        {
            // first run never break since we need a completed cache
            // unless force_break_ is true(default value is false)
            if (replay_feed_->unsub_symbol && replay_feed_->unsub_signal && force_break)
            {
                break;
            }
            
            if (market_updated && !replay_feed_->unsub_symbol)
            {
                simulated_td_->recv(msg_t{msg_t::PUB_MKT, nullptr});
                strategy_->recv(msg_t{msg_t::PUB_MKT, nullptr});
            }

            if (signal_updated && !replay_feed_->unsub_signal)
            {
                strategy_->recv(msg_t{msg_t::PUB_SIG, nullptr});
                count++;
            }

            simulated_td_->process_orders();
            market_updated = false;
            signal_updated = false;
        }
    }
    else
    {
        shutdown();
        replay_feed_->reset();
        simulated_td_->reset();
        trade_server_ = trade_server_t::new_trade_server(simulated_td_, true);
        strategy_ = strategy_t::new_strategy(strategy_name, trading_day_, trade_server_, replay_feed_);
        strategy_->start();

        PLOUTUS_LOGW("[regression_fast] before run: bridge regression_fast reset size {}", replay_feed_->cached_updates_.size());
        strategy_->show_pnl();
        for (unsigned i = 0; i < replay_feed_->cached_updates_.size(); i++)
        {
            if (replay_feed_->unsub_symbol && replay_feed_->unsub_signal)
            {
                break;
            }
            bool market_updated = false;
            bool signal_updated = false;
            replay_feed_->restore_cached_update(i, market_updated, signal_updated);
            if (market_updated && !replay_feed_->unsub_symbol)
            {
                simulated_td_->recv(msg_t{msg_t::PUB_MKT, nullptr});
                strategy_->recv(msg_t{msg_t::PUB_MKT, nullptr});
            }

            if (signal_updated && !replay_feed_->unsub_signal)
            {
                strategy_->recv(msg_t{msg_t::PUB_SIG, nullptr});
                count ++;
            }

            simulated_td_->process_orders();
        }
    }

    PLOUTUS_LOGW("[regression_fast] after run: bridge regression_fast run {} updates", count);
    strategy_->show_pnl();
    return strategy_->get_lastupdate();
}

void regression_fast_t::check_stat()
{
    replay_feed_->check_stat();
}

double regression_fast_t::get_total_pnl()
{
    return strategy_->get_pnl();
}

uint64_t regression_fast_t::get_lastupdate()
{
    return strategy_->get_lastupdate();
}

int regression_fast_t::get_rejected_order()
{
    return simulated_td_->get_rejected_order();
}

int regression_fast_t::get_filled_order()
{
    return simulated_td_->get_filled_order();
}

int regression_fast_t::get_cancel_qty()
{
    return simulated_td_->get_cancel_qty();
}

int regression_fast_t::get_filled_qty()
{
    return simulated_td_->get_filled_qty();
}

double regression_fast_t::get_slippage()
{
    return strategy_->get_slippage();
}

double regression_fast_t::get_pos_signal()
{
    return strategy_->get_pos_signal();
}

double regression_fast_t::get_neg_signal()
{
    return strategy_->get_neg_signal();
}
