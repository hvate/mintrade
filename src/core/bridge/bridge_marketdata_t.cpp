/*
 * 2026 Hvate
 * All rights reserved.
 *
 * bridge_marketdata_t 实现 — ss_t 从二进制 storage 读行情、register_receptor 分发，run 主回放循环。
 */

#include "ploutus/time/utils.h"
#include "bridge_marketdata_t.h"
#include "ploutus/protobuf/storage_t.h"
#include "protobuf/subscription_t.pb.h"
#include "ploutus/trade/trade_server_t.h"
#include "ploutus/utils/symbol_parser_t.h"
#include "ploutus/utils/signal_parser_t.h"
#include "ploutus/exchange/md_monitor_t.h"

using boost::filesystem::path;

using namespace ploutus::bridge;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::subscription_t;
using ploutus::protobuf::unsubscription_result_t;

using ploutus::os::ifstream;
using ploutus::time::str2nano;
using ploutus::time::nano_in_day;
using ploutus::signal::market_data_t;
using ploutus::trade::trade_server_t;
using ploutus::utils::symbol_parser_t;
using ploutus::exchange::md_monitor_t;
using ploutus::endian::little_to_native_inplace;

static const uint64_t day_open = str2nano("09:00:00");
static const uint64_t day_close = str2nano("15:00:00");
static const uint64_t night_open = str2nano("21:00:00");
static const uint64_t night_close = nano_in_day(str2nano("02:30:00"));

class bridge_marketdata_t::ss_t : public ploutus::i::sender_i, public md_monitor_t
{
    public:
        ss_t(const std::string inputfile, std::shared_ptr<ploutus::exchange::td_sim_i> td)
            : td_(td)
        {
            path filepath(inputfile);
            ifs_.reset(new ifstream(filepath.string(), ifstream::binary));
        }

        virtual void send(msg_t& msg, std::shared_ptr<ploutus::i::receptor_i> receptor) final
        {
            if (msg.type == msg_t::SUB_SYM)
            {
                auto& sub_mkt = *static_cast<subscription_t *>(msg.buf);
                PLOUTUS_LOGD("sub sym {}", sub_mkt.name());

                if (!sub_mkt.is_local())
                {
                    PLOUTUS_LOGW("[bridge_marketdata_t] reject non-local symbol subscription {}", sub_mkt.name());
                    market_data_t md;
                    md.contract = sub_mkt.name();
                    md.is_accept = false;
                    msg_t ack = {msg_t::ACK_MKT, &md};
                    receptor->recv(ack);
                    return;
                }

                if (!symbol_parser_t::has_contract(sub_mkt.name()))
                {
                    PLOUTUS_LOGW("[bridge_marketdata_t] reject invalid symbol subscription {}", sub_mkt.name());
                    market_data_t md;
                    md.contract = sub_mkt.name();
                    md.is_accept = false;
                    msg_t ack = {msg_t::ACK_MKT, &md};
                    receptor->recv(ack);
                    return;
                }

                auto contract = symbol_parser_t::get_contract(sub_mkt.name());
                add_md(contract);
                msg_t ack = {msg_t::ACK_MKT, &contract2md_[contract]};
                td_->recv(ack);
                receptor->recv(ack);
                register_receptor(contract, receptor);
            }
            else if (msg.type == msg_t::SUB_SIG)
            {
            }
            else if (msg.type == msg_t::UNS_SYM)
            {
                PLOUTUS_LOGI("[bridge_marketdata_t] unsubscribe symbol");
                std::set<std::string> unused_contracts;
                unregister_receptor(receptor, unused_contracts);

                unsubscription_result_t result;
                result.set_is_complete(true);
                msg_t msg = { msg_t::AKU_MKT, &result };
                receptor->recv(msg);
            }
            else if (msg.type == msg_t::UNS_SIG)
            {
            }
            else
            {
                PLOUTUS_LOGD("msg type {}", msg.type);
                return;
            }
        }

        void check_stat()
        {
            for (auto const& it : contract2md_)
            {
                auto receptors = find_receptors(it.first);
                PLOUTUS_LOGD("[bridge_marketdata_t] contract {} strat {}", it.first, receptors.size());
            }
        }

        bool run_md(std::string& contract)
        {
            uint32_t size = 0;
            std::string data;
            ploutus::protobuf::market_data_t md;

            if (ifs_->read((char*)&size, sizeof(size)))
            {
                little_to_native_inplace(size);
                data.resize(size);
                ifs_->read(&data[0], size);
                md.ParseFromString(data);
                contract = md.contract();
                update_md(md);
                return true;
            }
            return false;
        }

        void update_md(const ploutus::protobuf::market_data_t& md)
        {
            std::string contract = md.contract();
            uint64_t md_time = md.timestamps().exchange();
            uint64_t local_time = md.timestamps().dataserver();

            if (contract2md_.find(contract) != contract2md_.end())
            {
                contract2md_[contract].volume = md.volume();
                contract2md_[contract].turnover = md.turnover();
                contract2md_[contract].lastprice = md.lastprice();
                contract2md_[contract].openinterest = md.openinterest();
                contract2md_[contract].bid[0].price = md.bid(0).price();
                contract2md_[contract].ask[0].price = md.ask(0).price();
                contract2md_[contract].bid[0].volume = md.bid(0).volume();
                contract2md_[contract].ask[0].volume = md.ask(0).volume();
                contract2md_[contract].timestamps.exchange = md.timestamps().exchange();
                contract2md_[contract].timestamps.dataserver = md.timestamps().dataserver();

                if (md.has_max_price())
                {
                    contract2md_[contract].max_price = md.max_price();
                }

                if (md.has_min_price())
                {
                    contract2md_[contract].min_price = md.min_price();
                }

                if (md.has_lowest_price())
                {
                    contract2md_[contract].lowest_price = md.lowest_price();
                }

                if (md.has_highest_price())
                {
                    contract2md_[contract].highest_price = md.highest_price();
                }

                if (md.has_open_price())
                {
                    contract2md_[contract].open_price = md.open_price();
                }
            }
        }

    private:
        void add_md(const std::string& contract)
        {
            contract2md_[contract].contract = contract;
            contract2md_[contract].timestamps.exchange = 0L;
            contract2md_[contract].is_accept = true;
        }

    private:
        std::shared_ptr<ifstream> ifs_;
        std::shared_ptr<ploutus::exchange::td_sim_i> td_;
        std::unordered_map<std::string, market_data_t> contract2md_;
};

bridge_marketdata_t::bridge_marketdata_t(const std::string& inputfile, const std::string& tradingday, std::shared_ptr<ploutus::exchange::td_sim_i> td)
    : bridge_t(td), tradingday_(tradingday), ss_(new ss_t(inputfile, td))
{
    PLOUTUS_LOGD("bridge regreession_multi load update_file {}", inputfile);
}

void bridge_marketdata_t::add_strategy(const std::string& strategy)
{
    std::shared_ptr<bridge_t::strat_t> strat = bridge_t::strat_t::new_strategy(strategy, tradingday_, trade_server_t::new_trade_server(td_, true), ss_);
    strat->start();
    strat->show_pnl();
    strats_.push_back(strat);
}

uint64_t bridge_marketdata_t::run()
{
    std::string contract;
    std::vector<std::shared_ptr<ploutus::i::receptor_i>> receptors;

    while(ss_->run_md(contract))
    {
        if (ss_->empty())
        {
            break;
        }

        receptors = ss_->find_receptors(contract);
        if (receptors.empty())
        {
            continue;
        }

        td_->recv(msg_t{msg_t::PUB_MKT, nullptr});
        for (auto receptor : receptors)
        {
            receptor->recv(msg_t{msg_t::PUB_MKT, nullptr});
        }

        td_->process_orders();
        
        contract = "";
        receptors.clear();
    }

    for (auto s : strats_)
    {
        s->show_pnl();
    }

    return get_lastupdate();
}
