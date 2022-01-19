/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 * @author, Ping Xu
 */
#include "self_trade_checker_t.h"
#include "../../log/logger_t.h"
#include <cassert>

using namespace ploutus::trade;

using ploutus::protobuf::place_order_t;
using ploutus::protobuf::order_result_t;
using ploutus::log::logger_t;

using std::shared_ptr;
using std::string;
using std::map;
using std::unique_lock;
using std::mutex;

static const char * const _LOG = "[SelfTradeChecker]: ";

class singler_checker_t
{
    public:
        singler_checker_t() = default;
        singler_checker_t(const singler_checker_t&) = delete;
        singler_checker_t & operator = (const singler_checker_t&) = delete;
        bool check(double price, int64_t volume)
        {
            unique_lock<mutex> lock(mutex_);
            return check_nolock(price, volume);
        }
        bool add(double price, int64_t volume)
        {
            unique_lock<mutex> lock(mutex_);
            if (check_nolock(price, volume))
            {
                if (volume > 0)
                {
                    m_buys[price] += volume;
                }
                else
                {
                    m_sells[price] += volume;
                }
                return true;
            }
            return false;
        }
        void remove(double price, int64_t volume)
        {
            unique_lock<mutex> lock(mutex_);
            if (volume > 0)
            {
                if (m_buys.find(price) == m_buys.end())
                {
                    return;
                }
                m_buys[price] -= volume;
                if (m_buys[price] == 0)
                {
                    m_buys.erase(price);
                }
            }
            else
            {
                if (m_sells.find(price) == m_sells.end())
                {
                    return;
                }
                m_sells[price] -= volume;
                if (m_sells[price] == 0)
                {
                    m_sells.erase(price);
                }
            }
        }
    private:
        bool check_nolock(double price, int64_t volume)
        {
            if (volume > 0)
            {
                if (m_sells.empty())
                {
                    return true;
                }
                auto it = m_sells.begin();
                return price < (*it).first;
            }
            else
            {
                if (m_buys.empty())
                {
                    return true;
                }
                auto rit = m_buys.rbegin();
                return price > (*rit).first;
            }
        }
    private:
        mutex mutex_;
        map<double, int64_t> m_buys;
        map<double, int64_t> m_sells;
};

class self_trade_checker_t::impl_t
{
    public:
        bool pre_place_order(
                protobuf::place_order_t & order,
                protobuf::order_result_t & result)
        {
            bool ret = false;
            auto & checker = get_checker(order.contract());
            if (order.time_condition() == place_order_t::GFD)
            {
                ret = checker.add(order.price(), order.volume());
            }
            else
            {
                ret = checker.check(order.price(), order.volume());
            }
            if (!ret)
            {
                result.set_done(true);
                result.set_status(order_result_t::REJECT);
                result.set_reason(order_result_t::SELF_TRADE);
            }
            return ret;
        }
        bool post_place_order(
                protobuf::place_order_t & order,
                protobuf::order_result_t &,
                const bool success)
        {
            if (!success)
            {
                auto & checker = get_checker(order.contract());
                if (order.time_condition() == place_order_t::GFD)
                {
                    checker.remove(order.price(), order.volume());
                }
            }
            return success;
        }
        void pre_on_result(
                protobuf::order_result_t & result)
        {
            if (result.done()
                    && result.time_condition() == place_order_t::GFD)
            {
                auto & checker = get_checker(result.contract());
                checker.remove(result.target_px(), result.target_vo());
            }
        }
        void post_on_result(
                protobuf::order_result_t &)
        {
        }
    private:
        singler_checker_t & get_checker(const string & contract)
        {
            unique_lock<mutex> lock(mutex_);
            return m_checkers[contract];
        }
    private:
        mutex mutex_;
        map<string, singler_checker_t> m_checkers;
};

self_trade_checker_t::self_trade_checker_t(
        const shared_ptr<order_handler_i> & handler)
    : order_handler_i(handler), m_impl(new impl_t{})
{
}

shared_ptr<self_trade_checker_t> self_trade_checker_t::new_self_trade_checker(
    const shared_ptr<order_handler_i> & handler)
{
    return shared_ptr<self_trade_checker_t>(
        new self_trade_checker_t(handler));
}

self_trade_checker_t::~self_trade_checker_t()
{
}

bool self_trade_checker_t::pre_place_order(
    place_order_t & order,
    order_result_t & result)
{
    return m_impl->pre_place_order(order, result);
}

bool self_trade_checker_t::post_place_order(
        place_order_t & order,
        order_result_t & result,
        const bool success)
{
    return m_impl->post_place_order(order, result, success);
}

void self_trade_checker_t::pre_on_result(
        protobuf::order_result_t & result)
{
    m_impl->pre_on_result(result);
}

void self_trade_checker_t::post_on_result(
        protobuf::order_result_t & result)
{
    m_impl->post_on_result(result);
}



