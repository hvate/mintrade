/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 * @author Zhenyu Wu
 */

#include "regression_t.h"
#include "src/ploutus/i/sender_i.h"
#include "src/ploutus/log/logger_t.h"
#include "src/ploutus/signal/signal_t.h"
#include "src/ploutus/protobuf/order_t.pb.h"
#include "src/ploutus/protobuf/signal_t.pb.h"
#include "src/ploutus/time/calendar_time_t.h"
#include "src/ploutus/utils/symbol_parser_t.h"
#include "src/ploutus/protobuf/market_data_t.pb.h"
#include "src/ploutus/protobuf/subscription_t.pb.h"

#include <map>
#include <assert.h>


using namespace ploutus::bridge;
using ploutus::log::logger_t;
using ploutus::protobuf::msg_t;
using ploutus::signal::signal_t;
using ploutus::time::calendar_time_t;
using ploutus::utils::symbol_parser_t;
using ploutus::protobuf::market_data_t;
using ploutus::protobuf::place_order_t;
using ploutus::protobuf::subscription_t;
using ploutus::protobuf::order_result_t;
using ploutus::protobuf::subscription_signal_t;
using ploutus::protobuf::subscription_result_t;


class regression_t::ss_t: public i::sender_i
{
    public:
        virtual void send(protobuf::msg_t & msg, std::shared_ptr<ploutus::i::receptor_i> receptor) final
        {
            if (msg.type == msg_t::SUB_SYM)
            {
                auto & sub_mkt = *static_cast<subscription_t *>(msg.buf);
                subscription_result_t result;
                
                logger_t::verbose("sub sym {}", sub_mkt.name());
                
                assert(symbol_parser_t::has_contract(sub_mkt.name()));
                auto contract = symbol_parser_t::get_contract(sub_mkt.name());
                result.set_name(contract);
                result.set_is_accept(true);
                msg_t ack = {protobuf::msg_t::ACK_MKT, &result};
                receptor->recv(ack);
            }
            else if (msg.type == msg_t::SUB_SIG)
            {
                auto & sub_sig = *static_cast<subscription_signal_t *>(msg.buf);
                assert(sub_sig.is_local());
                const auto & name = sub_sig.subscription().name();
                init(name);
                msg_t ack = {msg_t::ACK_SIG, &name2signal_[name]};
                receptor->recv(ack);
            }
            else
            {
                assert(false);
            }
        }

        void update(const std::string &name, double value, uint64_t time)
        {
            name2signal_[name].value = value;
            name2signal_[name].time = time;
        }

    private:
        void init(const std::string &name)
        {
            name2signal_[name].name = name;
            name2signal_[name].is_accept = true;
            update(name, NAN, 0);
        }

    private:
        std::map<std::string, signal_t> name2signal_;
};

class regression_t::td_t: public i::sender_i
{
    public:
        virtual void send(protobuf::msg_t & msg, std::shared_ptr<ploutus::i::receptor_i> receptor) final
        {
            assert(msg.type == msg_t::PLC_ORD);
            auto now = calendar_time_t::local_time().nano_since_epoch();
            auto & place_order = *static_cast<place_order_t*>(msg.buf);
            order_result_t order_result;
            order_result.set_contract(place_order.contract());
            order_result.set_local_id(now);
            order_result.set_status(order_result_t::NEW);
            order_result.set_timestamp(now);
            receptor->recv(msg_t{msg_t::ORD_STS, &order_result});
            place_order.SerializeToString(&order_);
        }

        std::string spit()
        {
            auto aux = order_;
            order_.clear();
            return aux;
        }

    private:
        std::string order_;
};

regression_t::regression_t(const std::string & param)
    : td_(new td_t),
      ss_(new ss_t),
      core_(core_t::new_strategy(param, "", td_, ss_))
{
    logger_t::info("bridge load strategy {} ", param);
    core_->start();
}

std::string regression_t::spit()
{
    return td_->spit();
}

void regression_t::feed(int type, const std::string & buffer)
{
    if (type == msg_t::PUB_MKT)
    {
        core_feed<market_data_t>(type, buffer);
    }
    else if (type == msg_t::PUB_SIG)
    {
        using ps_t = protobuf::signal_t;
        ps_t ps;
        ps.ParseFromString(buffer);
        const ps_t * cur = &ps;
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
        assert(false);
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
