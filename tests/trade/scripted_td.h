/*
 * 2026 Hvate
 * All rights reserved.
 *
 * scripted_td.h — Ts 单测用的柜台和策略替身：柜台记下报单和撤单，回报由测试逐条推送。
 */
#ifndef __PLOUTUS_TESTS_SCRIPTED_TD__
#define __PLOUTUS_TESTS_SCRIPTED_TD__

#include <protobuf/msg_t.h>
#include <protobuf/order_t.pb.h>
#include <ploutus/interface/sender_i.h>
#include <ploutus/interface/receptor_i.h>
#include <ploutus/interface/order_recovery_i.h>
#include <ploutus/interface/td_session_source_i.h>

#include <memory>
#include <string>
#include <vector>
#include <cstdint>
#include <catch.hpp>

namespace ts_test
{
    using ploutus::protobuf::msg_t;
    using ploutus::protobuf::place_order_t;
    using ploutus::protobuf::cancel_order_t;
    using ploutus::protobuf::order_result_t;

    using ploutus::protobuf::td_session_t;

    /** 策略替身：收下所有 ORD_STS 和 TD_SESSION */
    class collector_t final : public ploutus::i::receptor_i
    {
        public:
            void recv(const msg_t& msg) override
            {
                if (msg.type == msg_t::ORD_STS)
                {
                    results.push_back(*static_cast<const order_result_t*>(msg.buf));
                }
                else if (msg.type == msg_t::TD_SESSION)
                {
                    sessions.push_back(static_cast<const td_session_t*>(msg.buf)->state());
                }
            }

            std::vector<order_result_t> results;
            std::vector<td_session_t::state_t> sessions;
    };

    /** 柜台替身：记下报单和撤单，不自动回报；Td 单号从 901 起 */
    class scripted_td_t : public ploutus::i::sender_i
    {
        public:
            struct submission_t
            {
                place_order_t order;
                std::weak_ptr<ploutus::i::receptor_i> receptor;
                uint64_t td_id = 0;
            };

            void send(msg_t& request, std::shared_ptr<ploutus::i::receptor_i> receptor) override
            {
                if (request.type == msg_t::QUE_ORD)
                {
                    ++queries;
                }
                else if (request.type == msg_t::PLC_ORD)
                {
                    submissions.push_back({ *static_cast<const place_order_t*>(request.buf), receptor, 900 + submissions.size() + 1 });
                }
                else if (request.type == msg_t::ABT_ORD)
                {
                    cancels.push_back(*static_cast<const cancel_order_t*>(request.buf));
                }
            }

            /** 按第 index 笔报单推一条回报：filled / canceled 为不带符号的累计手数 */
            void report(const std::size_t index, const order_result_t::status_t status, const int64_t filled, const int64_t canceled,
                        const double price = 0.0, const double avg_px = 0.0)
            {
                const auto& order = submissions.at(index).order;
                const int64_t sign = order.volume() > 0 ? 1 : -1;
                order_result_t result = base_result(index, status);
                result.set_done(status == order_result_t::FILLED || status == order_result_t::CANCEL
                    || status == order_result_t::REJECT);
                result.set_filled_volume(filled * sign);
                result.set_cancel_volume(canceled * sign);
                result.set_remain_volume(order.volume() - (filled + canceled) * sign);
                if (price > 0.0) result.set_price(price);

                if (avg_px > 0.0) result.set_avg_filled_px(avg_px);
                deliver(index, result);
            }

            /** 第 index 笔报单的撤单被柜台拒绝 */
            void cancel_rejected(const std::size_t index)
            {
                order_result_t result = base_result(index, order_result_t::CANCEL_REJECTED);
                result.set_done(false);
                result.set_filled_volume(0);
                result.set_cancel_volume(0);
                result.set_remain_volume(submissions.at(index).order.volume());
                deliver(index, result);
            }

            std::vector<submission_t> submissions;
            std::vector<cancel_order_t> cancels;
            std::size_t queries = 0;

        private:
            order_result_t base_result(const std::size_t index, const order_result_t::status_t status) const
            {
                const auto& submitted = submissions.at(index);
                const auto& order = submitted.order;
                order_result_t result;
                result.set_local_id(submitted.td_id);
                result.set_contract(order.contract());
                result.set_exchange_id("E" + std::to_string(submitted.td_id));
                result.set_status(status);
                result.set_direction(order.direction());
                result.set_time_condition(order.time_condition());
                result.set_target_px(order.price());
                result.set_target_vo(order.volume());
                return result;
            }

            void deliver(const std::size_t index, order_result_t& result)
            {
                const auto receptor = submissions.at(index).receptor.lock();
                REQUIRE(receptor != nullptr);
                result.set_timestamp(++clock_);
                receptor->recv(msg_t{ msg_t::ORD_STS, &result });
            }

            uint64_t clock_ = 1000;
    };

    /** 带连接状态和查单的柜台替身：push 推一条 TD_SESSION，reconcile_order 只记下 Td 单号 */
    class session_td_t final : public scripted_td_t, public ploutus::i::td_session_source_i,
        public ploutus::i::order_recovery_i
    {
        public:
            void set_session_receptor(const std::shared_ptr<ploutus::i::receptor_i>& receptor) override
            {
                listener_ = receptor;
                if (has_state_) deliver();
            }

            void reconcile_order(const uint64_t td_id, const std::string&, const std::string&,
                                 const std::shared_ptr<ploutus::i::receptor_i>&) override
            {
                reconciled.push_back(td_id);
            }

            void push(const td_session_t::state_t state)
            {
                state_ = state;
                has_state_ = true;
                deliver();
            }

            /** 登录成功，带柜台交易日（和 CTP 一样随 LOGGED_IN 推出去） */
            void log_in(const std::string& trading_day)
            {
                trading_day_ = trading_day;
                push(td_session_t::LOGGED_IN);
            }

            std::vector<uint64_t> reconciled;

        private:
            void deliver()
            {
                const auto listener = listener_.lock();
                if (!listener) return;

                td_session_t session;
                session.set_state(state_);
                session.set_code(state_ == td_session_t::DISCONNECTED ? 4097 : 0);
                if (!trading_day_.empty()) session.set_trading_day(trading_day_);
                msg_t msg{ msg_t::TD_SESSION, &session };
                listener->recv(msg);
            }

            std::weak_ptr<ploutus::i::receptor_i> listener_;
            td_session_t::state_t state_ = td_session_t::DISCONNECTED;
            std::string trading_day_;
            bool has_state_ = false;
    };

    inline place_order_t make_order(const std::string& contract, const int64_t volume, const double price,
                                    const place_order_t::time_condition_t condition = place_order_t::GFD)
    {
        place_order_t order;
        order.set_contract(contract);
        order.set_volume(volume);
        order.set_price(price);
        order.set_time_condition(condition);
        return order;
    }
} // namespace ts_test

#endif
