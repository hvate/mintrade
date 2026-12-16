/*
 * 2026 Hvate
 * All rights reserved.
 *
 * bridge::regression_host_t 实现 — injected_market_feed_t 模拟 SUB_SYM/SUB_SIG 立即 ACK；simulated_order_gateway_t 简化 NEW/ACCEPT/FILLED 回报链。
 */

#include "regression_host_t.h"
#include "ploutus/log/logger_t.h"
#include "protobuf/subscription_t.pb.h"
#include "ploutus/time/calendar_time_t.h"
#include "ploutus/utils/symbol_parser_t.h"
#include "ploutus/protobuf/order_result_ops.h"

#include <cmath>
#include <vector>
#include <utility>

using namespace ploutus::bridge;
using ploutus::protobuf::msg_t;
using ploutus::signal::signal_t;
using ploutus::time::calendar_time_t;
using ploutus::utils::symbol_parser_t;
using ploutus::protobuf::market_data_t;
using ploutus::protobuf::place_order_t;
using ploutus::protobuf::subscription_t;
using ploutus::protobuf::order_result_t;
using ploutus::protobuf::init_order_result;
using ploutus::protobuf::subscription_signal_t;
using native_md_t = ploutus::types::market_data_t;

class regression_host_t::injected_market_feed_t : public i::sender_i
{
    public:
        virtual void send(protobuf::msg_t& msg, std::shared_ptr<ploutus::i::receptor_i> receptor) final
        {
            if (msg.type == msg_t::SUB_SYM)
            {
                auto& sub_mkt = *static_cast<subscription_t*>(msg.buf);
                PLOUTUS_LOGD("[regression] sub sym {}", sub_mkt.name());

                if (!symbol_parser_t::has_contract(sub_mkt.name()))
                {
                    PLOUTUS_LOGW("[regression] reject invalid symbol subscription {}", sub_mkt.name());
                    native_md_t md;
                    md.is_accept = false;
                    md.contract = sub_mkt.name();
                    msg_t ack = { protobuf::msg_t::ACK_MKT, &md };
                    receptor->recv(ack);
                    return;
                }

                auto& md = market_data_by_symbol_[sub_mkt.name()];
                md.contract = symbol_parser_t::get_contract(sub_mkt.name());
                md.is_accept = true;
                msg_t ack = {protobuf::msg_t::ACK_MKT, &md};
                receptor->recv(ack);
            }
            else if (msg.type == msg_t::SUB_SIG)
            {
                auto& sub_sig = *static_cast<subscription_signal_t*>(msg.buf);
                const auto& name = sub_sig.subscription().name();
                initialize_signal(name);

                msg_t ack = {msg_t::ACK_SIG, &signals_by_name_[name]};
                receptor->recv(ack);
            }
            else
            {
                PLOUTUS_UNREACHABLE("bridge::regression_host_t::injected_market_feed_t: unexpected msg type {}", msg.type);
            }
        }

        void update_signal(const std::string& name, double value, uint64_t timestamp)
        {
            auto& signal = signals_by_name_[name];
            signal.time = timestamp;
            signal.value = value;
        }

        void update_market_data(const market_data_t& pb_md)
        {
            const auto symbol = symbol_parser_t::get_symbol(pb_md.contract());
            auto& md = market_data_by_symbol_[symbol];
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

            if (pb_md.has_max_price()) md.max_price = pb_md.max_price();

            if (pb_md.has_min_price()) md.min_price = pb_md.min_price();

            if (pb_md.has_open_price()) md.open_price = pb_md.open_price();

            if (pb_md.has_highest_price()) md.highest_price = pb_md.highest_price();

            if (pb_md.has_lowest_price()) md.lowest_price = pb_md.lowest_price();
        }

    private:
        void initialize_signal(const std::string& name)
        {
            signals_by_name_[name].name = name;
            signals_by_name_[name].is_accept = true;
            update_signal(name, NAN, 0);
        }

    private:
        std::map<std::string, signal_t> signals_by_name_;
        std::map<std::string, native_md_t> market_data_by_symbol_;
};

class regression_host_t::simulated_order_gateway_t : public i::sender_i
{
    public:
        virtual void send(protobuf::msg_t& msg, std::shared_ptr<ploutus::i::receptor_i> receptor) final
        {
            // 模拟 Ts 不查涨跌停
            if (msg.type == msg_t::PRC_LMT) return;

            assert(msg.type == msg_t::PLC_ORD);
            auto now = calendar_time_t::local_time().nano_since_epoch();
            auto& place_order = *static_cast<place_order_t*>(msg.buf);
            place_order.SerializeToString(&serialized_order_);

            order_result_t result;
            init_order_result(result, place_order, now, now, "bridge_regression_td");
            result.set_price(NAN);
            result.set_volume(0);
            result.set_cancel(0);
            receptor->recv(msg_t{msg_t::ORD_STS, &result});

            if (place_order.time_condition() == place_order_t::IOC)
            {
                emit_accept_and_fill(receptor, result, place_order);
            }
            else
            {
                pending_orders_.push_back({result, place_order, receptor});
            }
        }

        void fill_pending_orders()
        {
            for (auto& pending : pending_orders_)
            {
                emit_accept_and_fill(pending.receptor, pending.result, pending.place_order);
            }

            pending_orders_.clear();
        }

        std::string take_serialized_order()
        {
            auto payload = std::move(serialized_order_);
            serialized_order_.clear();
            return payload;
        }

    private:
        struct pending_order_t
        {
            order_result_t result;
            place_order_t place_order;
            std::shared_ptr<ploutus::i::receptor_i> receptor;
        };

        static void emit_accept_and_fill(std::shared_ptr<ploutus::i::receptor_i> receptor,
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
        std::vector<pending_order_t> pending_orders_;
        std::string serialized_order_;
};

regression_host_t::regression_host_t(const std::string& param)
  : order_gateway_(new simulated_order_gateway_t), market_feed_(new injected_market_feed_t), strategy_(strategy_t::new_strategy(param, "", order_gateway_, market_feed_))
{
    PLOUTUS_LOGI("[regression] bridge load strategy {}", param);
    strategy_->start();
}

std::string regression_host_t::spit()
{
    return take_serialized_order();
}

std::string regression_host_t::take_serialized_order()
{
    return order_gateway_->take_serialized_order();
}

void regression_host_t::feed(int type, const std::string& buffer)
{
    switch (type)
    {
        case msg_t::ORD_STS:
            forward_serialized_report<order_result_t>(type, buffer);
            break;

        case msg_t::PUB_MKT:
        {
            market_data_t market_update;
            market_update.ParseFromString(buffer);
            market_feed_->update_market_data(market_update);
            strategy_->recv(msg_t{msg_t::PUB_SIG, nullptr});
            strategy_->recv(msg_t{msg_t::PUB_MKT, nullptr});
            order_gateway_->fill_pending_orders();
        }
        break;

        case msg_t::PUB_SIG:
        {
            protobuf::signal_t signal_update;
            signal_update.ParseFromString(buffer);
            const auto* signal = &signal_update;

            for (;;)
            {
                market_feed_->update_signal(signal->name(), signal->value(), signal->time());
                if (!signal->has_more()) break;

                signal = &signal->more();
            }
            strategy_->recv(msg_t{msg_t::PUB_SIG, nullptr});
        }
        break;

        default:
            PLOUTUS_UNREACHABLE("bridge::regression_host_t::feed: unexpected msg type {}", type);
            break;
    }
}

double regression_host_t::get_pnl()
{
    return strategy_->get_pnl();
}

bool regression_host_t::is_stop()
{
    return strategy_->is_stop();
}

