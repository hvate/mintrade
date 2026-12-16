/*
 * 2026 Hvate
 * All rights reserved.
 *
 * regression_test — 单测共享 regression 构造与 protobuf 填充 helper。
 */
#ifndef __PLOUTUS_TESTS_REGRESSION_FIXTURE_H__
#define __PLOUTUS_TESTS_REGRESSION_FIXTURE_H__

#include <ploutus/interface/sender_i.h>
#include <ploutus/interface/receptor_i.h>
#include <ploutus/protobuf/msg_t.h>
#include "types/market_data_t.h"
#include <ploutus/signal/signal_t.h>
#include <ploutus/utils/symbol_parser_t.h>
#include <protobuf/subscription_t.pb.h>
#include <protobuf/market_data_t.pb.h>
#include <protobuf/signal_t.pb.h>
#include <protobuf/order_t.pb.h>

#include <map>
#include <cmath>
#include <string>

namespace regression_test
{
    inline uint64_t session_exchange_ns(int hour, int minute, int second = 0)
    {
        return static_cast<uint64_t>(hour * 3600 + minute * 60 + second) * 1000000000ULL;
    }

    inline void fill_native_md(ploutus::types::market_data_t& md,
                               const std::string& contract,
                               double bid,
                               double ask,
                               uint64_t exchange_ns,
                               uint64_t dataserver_ns = 0)
    {
        md.contract = contract;
        md.timestamps.exchange = exchange_ns;
        md.timestamps.dataserver = dataserver_ns ? dataserver_ns : exchange_ns + 1000000ULL;
        md.bid[0].price = bid;
        md.bid[0].volume = 10;
        md.ask[0].price = ask;
        md.ask[0].volume = 10;
        // 涨跌停一个交易日内不变：第一次填时按盘口 ±500 定下，之后不动
        if (!(md.max_price > 0.0))
        {
            md.max_price = ask + 500.0;
            md.min_price = bid - 500.0;
        }
        md.lastprice = (bid + ask) * 0.5;
    }

    inline void fill_pb_md(ploutus::protobuf::market_data_t& md,
                           const std::string& contract,
                           double bid,
                           double ask,
                           uint64_t exchange_ns)
    {
        md.set_contract(contract);
        md.mutable_timestamps()->set_exchange(exchange_ns);
        md.mutable_timestamps()->set_dataserver(exchange_ns + 1000000ULL);
        md.set_lastprice((bid + ask) * 0.5);
        md.set_volume(10);
        md.set_max_price(ask + 500.0);
        md.set_min_price(bid - 500.0);
        auto* b = md.add_bid();
        b->set_price(bid);
        b->set_volume(10);
        auto* a = md.add_ask();
        a->set_price(ask);
        a->set_volume(10);
    }

    inline void fill_pb_signal(ploutus::protobuf::signal_t& sig,
                               const std::string& name,
                               double value,
                               uint64_t time)
    {
        sig.set_name(name);
        sig.set_value(value);
        sig.set_time(time);
        sig.set_is_ready(true);
    }

    inline void fill_pb_order_result(ploutus::protobuf::order_result_t& result,
                                     const std::string& contract,
                                     uint64_t local_id,
                                     ploutus::protobuf::order_result_t::status_t status,
                                     bool done,
                                     int64_t filled_volume = 0,
                                     double avg_px = 0.0)
    {
        result.set_contract(contract);
        result.set_local_id(local_id);
        result.set_exchange_id(std::to_string(local_id));
        result.set_status(status);
        result.set_done(done);
        result.set_direction(ploutus::protobuf::place_order_t::OPEN);
        result.set_time_condition(ploutus::protobuf::place_order_t::IOC);
        result.set_remain_volume(done ? 0 : 1);
        result.set_filled_volume(filled_volume);
        result.set_cancel_volume(0);
        result.set_target_px(avg_px);
        result.set_target_vo(filled_volume);
        result.set_avg_filled_px(avg_px);
    }

    class regression_ss_fake_t final : public ploutus::i::sender_i
    {
        public:
            void send(ploutus::protobuf::msg_t& msg,
                      std::shared_ptr<ploutus::i::receptor_i> receptor) override
            {
                using namespace ploutus::protobuf;
                if (msg.type == msg_t::SUB_SYM)
                {
                    auto& sub = *static_cast<subscription_t*>(msg.buf);
                    auto& md = symbol_md_[sub.name()];
                    md.contract = ploutus::utils::symbol_parser_t::get_contract(sub.name());
                    md.is_accept = true;
                    fill_native_md(md, md.contract, 3200.0, 3210.0, session_exchange_ns(9, 30));
                    // 涨跌停由第一条行情定
                    md.max_price = 0.0;
                    md.min_price = 0.0;
                    receptor->recv(msg_t{msg_t::ACK_MKT, &md});
                }
                else if (msg.type == msg_t::SUB_SIG)
                {
                    auto& sub_sig = *static_cast<subscription_signal_t*>(msg.buf);
                    const auto& name = sub_sig.subscription().name();
                    auto& sig = signal_md_[name];
                    sig.name = name;
                    sig.is_accept = true;
                    sig.value = NAN;
                    sig.time = 0;
                    receptor->recv(msg_t{msg_t::ACK_SIG, &sig});
                }
                else if (msg.type == msg_t::UNS_SYM || msg.type == msg_t::UNS_SIG)
                {
                    // TOP/BAR unsubscribe after open; no-op for unit tests
                }
                else
                {
                    throw std::runtime_error("unexpected msg in regression_ss_fake_t");
                }
            }

            ploutus::types::market_data_t* md_for_port(const std::string& port)
            {
                auto it = symbol_md_.find(port);
                return it == symbol_md_.end() ? nullptr : &it->second;
            }

            void set_signal(const std::string& name, double value, uint64_t time)
            {
                signal_md_[name].value = value;
                signal_md_[name].time = time;
            }

            /** dataserver_ns 为本地收到时间；0 表示 exchange_ns + 1ms。 */
            void update_md(const std::string& port, double bid, double ask, uint64_t exchange_ns, uint64_t dataserver_ns = 0)
            {
                auto* md = md_for_port(port);
                if (md) fill_native_md(*md, md->contract, bid, ask, exchange_ns, dataserver_ns);
            }

        private:
            std::map<std::string, ploutus::types::market_data_t> symbol_md_;
            std::map<std::string, ploutus::signal::signal_t> signal_md_;
    };

} // namespace regression_test

#endif
