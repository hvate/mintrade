/*
 * 2026 Hvate
 * All rights reserved.
 *
 * bridge::regression_t 实现 — ss_t 模拟 SUB_SYM/SUB_SIG 立即 ACK；td_t 简化 NEW/ACCEPT/FILLED 回报链。
 */

#include "regression_t.h"
#include "ploutus/log/logger_t.h"
#include "protobuf/subscription_t.pb.h"
#include "ploutus/time/calendar_time_t.h"
#include "ploutus/utils/symbol_parser_t.h"
#include "ploutus/protobuf/order_result_op_t.h"

#include <cmath>
#include <vector>

using namespace ploutus::bridge;
using ploutus::protobuf::msg_t;
using ploutus::signal::signal_t;
using ploutus::time::calendar_time_t;
using ploutus::utils::symbol_parser_t;
using ploutus::protobuf::market_data_t;
using ploutus::protobuf::place_order_t;
using ploutus::protobuf::subscription_t;
using ploutus::protobuf::order_result_t;
using ploutus::protobuf::order_result_op_t;
using ploutus::protobuf::subscription_signal_t;
using native_md_t = ploutus::signal::market_data_t;

class regression_t::ss_t : public i::sender_i
{
    public:
        virtual void send(protobuf::msg_t& msg, std::shared_ptr<ploutus::i::receptor_i> receptor) final
        {
            if (msg.type == msg_t::SUB_SYM)
            {
                auto& sub_mkt = *static_cast<subscription_t*>(msg.buf);
                PLOUTUS_LOGD("sub sym {}", sub_mkt.name());

                if (!symbol_parser_t::has_contract(sub_mkt.name()))
                {
                    PLOUTUS_LOGW("[regression_t] reject invalid symbol subscription {}", sub_mkt.name());
                    native_md_t md;
                    md.is_accept = false;
                    md.contract = sub_mkt.name();
                    msg_t ack = { protobuf::msg_t::ACK_MKT, &md };
                    receptor->recv(ack);
                    return;
                }

                auto& md = name2md_[sub_mkt.name()];
                md.contract = symbol_parser_t::get_contract(sub_mkt.name());
                md.is_accept = true;
                msg_t ack = {protobuf::msg_t::ACK_MKT, &md};
                receptor->recv(ack);
            }
            else if (msg.type == msg_t::SUB_SIG)
            {
                auto& sub_sig = *static_cast<subscription_signal_t*>(msg.buf);
                const auto& name = sub_sig.subscription().name();
                init(name);

                msg_t ack = {msg_t::ACK_SIG, &name2signal_[name]};
                receptor->recv(ack);
            }
            else
            {
                PLOUTUS_UNREACHABLE("bridge::regression_t::ss_t: unexpected msg type {}", msg.type);
            }
        }

        void update(const std::string& name, double value, uint64_t time)
        {
            name2signal_[name].time = time;
            name2signal_[name].value = value;
        }

        void update_md(const market_data_t& pb_md)
        {
            const auto symbol = symbol_parser_t::get_symbol(pb_md.contract());
            auto& md = name2md_[symbol];
            md.contract = pb_md.contract();
            md.volume = pb_md.volume();
            md.turnover = pb_md.turnover();
            md.lastprice = pb_md.lastprice();
            md.openinterest = pb_md.openinterest();
            md.bid[0].price = pb_md.bid(0).price();
            md.bid[0].volume = pb_md.bid(0).volume();
            md.ask[0].price = pb_md.ask(0).price();
            md.ask[0].volume = pb_md.ask(0).volume();
            md.timestamps.exchange = pb_md.timestamps().exchange();
            md.timestamps.dataserver = pb_md.timestamps().dataserver();

            if (pb_md.has_max_price())
            {
                md.max_price = pb_md.max_price();
            }

            if (pb_md.has_min_price())
            {
                md.min_price = pb_md.min_price();
            }

            if (pb_md.has_open_price())
            {
                md.open_price = pb_md.open_price();
            }

            if (pb_md.has_highest_price())
            {
                md.highest_price = pb_md.highest_price();
            }

            if (pb_md.has_lowest_price())
            {
                md.lowest_price = pb_md.lowest_price();
            }
        }

    private:
        void init(const std::string& name)
        {
            name2signal_[name].name = name;
            name2signal_[name].is_accept = true;
            update(name, NAN, 0);
        }

    private:
        std::map<std::string, native_md_t> name2md_;
        std::map<std::string, signal_t> name2signal_;
};

class regression_t::td_t : public i::sender_i
{
    public:
        virtual void send(protobuf::msg_t& msg, std::shared_ptr<ploutus::i::receptor_i> receptor) final
        {
            assert(msg.type == msg_t::PLC_ORD);
            auto now = calendar_time_t::local_time().nano_since_epoch();
            auto& place_order = *static_cast<place_order_t*>(msg.buf);
            place_order.SerializeToString(&order_);

            order_result_op_t result;
            result.init(place_order, now, now, "bridge_regression_td");
            result.set_price(NAN);
            result.set_volume(0);
            result.set_cancel(0);
            receptor->recv(msg_t{msg_t::ORD_STS, &result});

            if (place_order.time_condition() == place_order_t::IOC)
            {
                emit_accept_filled(receptor, result, place_order);
            }
            else
            {
                pending_.push_back({result, place_order, receptor});
            }
        }

        void process_pending()
        {
            for (auto& pending : pending_)
            {
                emit_accept_filled(pending.receptor, pending.result, pending.place_order);
            }

            pending_.clear();
        }

        std::string spit()
        {
            auto aux = order_;
            order_.clear();
            return aux;
        }

    private:
        struct pending_order_t
        {
            order_result_op_t result;
            place_order_t place_order;
            std::shared_ptr<ploutus::i::receptor_i> receptor;
        };

        static void emit_accept_filled(std::shared_ptr<ploutus::i::receptor_i> receptor,
                                       order_result_t& result,
                                       const place_order_t& place_order)
        {
            msg_t rsp = {msg_t::ORD_STS, &result};
            result.set_status(order_result_t::ACCEPT);
            receptor->recv(rsp);

            const auto volume = place_order.volume();
            const auto price = place_order.price();
            result.set_status(order_result_t::FILLED);
            result.set_volume(volume);
            result.set_cancel(0);
            result.set_filled_volume(volume);
            result.set_cancel_volume(0);
            result.set_remain_volume(0);
            result.set_price(price);
            result.set_avg_filled_px(price);
            result.set_done(true);
            receptor->recv(rsp);
        }

    private:
        std::vector<pending_order_t> pending_;
        std::string order_;
};

regression_t::regression_t(const std::string& param)
  : td_(new td_t), ss_(new ss_t), core_(core_t::new_strategy(param, "", td_, ss_))
{
    PLOUTUS_LOGI("bridge load strategy {} ", param);
    core_->start();
}

std::string regression_t::spit()
{
    return td_->spit();
}

void regression_t::feed(int type, const std::string& buffer)
{
    if (type == msg_t::PUB_MKT)
    {
        market_data_t pb_md;
        pb_md.ParseFromString(buffer);
        ss_->update_md(pb_md);
        core_->recv(msg_t{msg_t::PUB_SIG, nullptr});
        core_->recv(msg_t{msg_t::PUB_MKT, nullptr});
        td_->process_pending();
    }
    else if (type == msg_t::PUB_SIG)
    {
        using ps_t = protobuf::signal_t;
        ps_t ps;
        ps.ParseFromString(buffer);
        const ps_t* cur = &ps;

        for (;;)
        {
            ss_->update(cur->name(), cur->value(), cur->time());
            if (!cur->has_more())
            {
                break;
            }

            cur = &cur->more();
        }

        core_->recv(msg_t{msg_t::PUB_SIG, nullptr});
    }
    else if (type == msg_t::ORD_STS)
    {
        core_feed<order_result_t>(type, buffer);
    }
    else
    {
        PLOUTUS_UNREACHABLE("bridge::regression_t::feed: unexpected msg type {}", type);
    }
}

double regression_t::get_pnl()
{
    return core_->get_pnl();
}

bool regression_t::is_stop()
{
    return core_->is_stop();
}

