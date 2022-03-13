/*
* Copyrights (c) 2014 Zhenyu Wu
* All rights reserved.
*/
#include "src/ploutus/utils/csv_t.h"
#include "src/ploutus/time/calendar_time_t.h"
#include "src/ploutus/protobuf/market_data_t.pb.h"
#include "src/ploutus/protobuf/subscription_t.pb.h"

#include "cond_trader_t.h"
#include <fstream>

using namespace ploutus::pricer;
using ploutus::utils::csv_t;
using ploutus::protobuf::msg_t;
using ploutus::time::calendar_time_t;
using ploutus::protobuf::market_data_t;
using ploutus::protobuf::place_order_t;
using ploutus::protobuf::subscription_t;

using boost::filesystem::path;

void cond_trader_t::do_parse_mode(const std::string& mode)
{
    if (mode.empty())
    {
        return;
    }

    switch (std::toupper(mode[0]))
    {
        case 'B':
            mode_ |= BUY_BIT;
            break;

        case 'S':
            mode_ &= ~BUY_BIT;
            break;

        default:
            return;
    }

    if (mode.size() < 2)
    {
        return;
    }

    switch (std::toupper(mode[1]))
    {
        case 'I':
            mode_ |= IMMEDEATE_BIT;
            break;

        default:
            return;
    }
}

bool cond_trader_t::do_parse_trade_price(const std::string& trade_price)
{
    assert(trade_price.size());
    mode_ |= LIMIT_BIT;
    switch (toupper(trade_price[0]))
    {
        case 'U':
            mode_ |= UPPER_BIT;
            return true;
        
        case 'L':
            mode_ &= ~UPPER_BIT;
            return true;

        case 'S':
            return false;
        
        default:
            mode_ &= ~LIMIT_BIT;
            trade_price_ = std::stod(trade_price);
            return true;
    }
}

void cond_trader_t::do_parse_price_cond(const std::string& price_cond)
{
    price_ = trade_price_ = 0.0;
    auto price_pos = price_cond.find_first_not_of(">=<");
    if (price_pos == std::string::npos)
    {
        return;
    }

    price_ = trade_price_ = std::stod(price_cond.substr(price_pos));
    switch (price_cond[0])
    {
        case '>':
            mode_ &= ~LESS_BIT;
            break;

        case '<':
            mode_ |= LESS_BIT;
            break;

        default:
            return;
    }

    if (price_cond.size() < 2)
    {
        return;
    }

    if (price_cond[1] == '=')
    {
        mode_ |= EQUAL_BIT;
    }
}

bool cond_trader_t::do_check_price_cond(const double& price)
{
    if ((mode_ & LESS_BIT) && price < price_)
    {
        return true;
    }

    if (!(mode_ & LESS_BIT) && price > price_)
    {
        return true;
    }

    const double delta = 0.01;
    if ((mode_ & EQUAL_BIT) && abs(price - price_) < delta)
    {
        return true;
    }
    return false;
}

void cond_trader_t::do_deduce_upper_low()
{
    if (mode_ & BUY_BIT)
    {
        mode_ |= UPPER_BIT;
    }
    else
    {
        mode_ &= ~UPPER_BIT;
    }
}

cond_trader_t::cond_trader_t(std::shared_ptr<ploutus::i::sender_i> trader, const std::string & instr, const path & trade_file, const bool to_buy) 
    : trader_(trader),
      done_(true),
      mode_(to_buy ? BUY_BIT | LESS_BIT: 0)
{
    csv_t csv(trade_file);
    while (const auto row = csv.next_row())
    {
        assert(row.col_num() >= 3);
        if (row.col_num() < 3 || row.as_string(0) != instr)
        {
            continue;
        }

        done_.store(false);
        do_parse_price_cond(row.as_string(1));
        volume_ = row.as_uint(2);
        if (row.col_num() < 4)
        {
            return;
        }

        bool know_trade_price = do_parse_trade_price(row.as_string(3));
        if (row.col_num() >= 5)
        {
            do_parse_mode(row.as_string(4));
        }
        if (!know_trade_price)
        {
            do_deduce_upper_low();
        }
    }
}

cond_trader_t::cond_trader_t(std::shared_ptr<ploutus::i::sender_i> trader, const std::string & instr, const std::string & price_cond, const uint64_t & volume, const std::string & trade_price, const std::string & mode)
    : trader_(trader),
      volume_(volume),
      done_(false),
      mode_(0)
{
    do_parse_price_cond(price_cond);
    if (trade_price.empty())
    {
        return;
    }

    bool know_trade_price = do_parse_trade_price(trade_price);
    if (!mode.empty())
    {
        do_parse_mode(mode);
    }

    if (!know_trade_price)
    {
        do_deduce_upper_low();
    }
}

void cond_trader_t::do_trade()
{
    done_.store(true);
    order_.set_timestamp(calendar_time_t::local_time().nano_since_epoch());
    order_.set_price(trade_price_);
    order_.set_volume((mode_ & BUY_BIT) ? volume_ : -volume_);
    order_.set_direction(
            (mode_ & BUY_BIT) ? place_order_t::OPEN : place_order_t::CLOSE_TODAY);
    msg_t msg = { msg_t::PLC_ORD, &order_ };
    trader_->send(msg, shared_from_this());
}

static inline void _subscribe_pricer(std::shared_ptr<ploutus::i::sender_i> monitor, const std::string & instr, std::shared_ptr<cond_trader_t> pricer)
{
    subscription_t subscription; 
    subscription.set_name(instr);
    msg_t msg = { msg_t::SUB_MKT, &subscription };
    monitor->send(msg, pricer);
}

void cond_trader_t::do_init(std::shared_ptr<ploutus::i::sender_i> monitor, std::shared_ptr<cond_trader_t> & pricer, const std::string & instr)
{
    pricer->order_.set_contract(instr);
    pricer->order_.set_time_condition(place_order_t::IOC);
    if (pricer->done_.load())
    {
        pricer.reset();
        return;
    }

    if (pricer->mode_ & IMMEDEATE_BIT)
    {
        pricer->do_trade();
        return;
    }

    _subscribe_pricer(monitor, instr, pricer);
}

std::shared_ptr<cond_trader_t> cond_trader_t::new_cond_trader(
    std::shared_ptr<ploutus::i::sender_i> monitor, 
    std::shared_ptr<ploutus::i::sender_i> trader, 
    const std::string & instr, 
    const path & trade_file, 
    const bool to_buy)
{
    auto pricer = std::shared_ptr<cond_trader_t>(new cond_trader_t(trader, instr, trade_file, to_buy));
    do_init(monitor, pricer, instr);
    return pricer;
}
std::shared_ptr<cond_trader_t> cond_trader_t::new_cond_trader(
    std::shared_ptr<ploutus::i::sender_i> monitor,
    std::shared_ptr<ploutus::i::sender_i> trader,
    const std::string & instr,
    const std::string & price_cond,
    const uint64_t & volume,
    const std::string & trade_price,
    const std::string & mode)
{
    auto pricer = std::shared_ptr<cond_trader_t>(new cond_trader_t(trader, instr, price_cond, volume, trade_price, mode));
    do_init(monitor, pricer, instr);
    return pricer;
}

cond_trader_t::~cond_trader_t()
{
}

void cond_trader_t::recv(const msg_t & msg)
{
    if (msg.type != msg_t::PUB_MKT)
    {
        return;
    }

    if (!done_.load())
    {
        const market_data_t & md = *static_cast<const market_data_t *>(msg.buf);
        double price = md.lastprice();
        if (mode_ & LIMIT_BIT)
        {
            trade_price_ = (mode_ & BUY_BIT) ? price * 1.1 : price *0.9;
            mode_ &= ~LIMIT_BIT;
        }

        if (do_check_price_cond(price))
        {
            do_trade();
        }
    }
}
