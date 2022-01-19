/*
 * Copyrights (c) 2016 Zhenyu Wu
 * All rights reserved.
 */
#include "../time/calendar_time_t.h"
#include "../protobuf/msg_t.h"
#include "td_console_t.h"
#include "protobuf/subscription_t.pb.h"
#include "protobuf/market_data_t.pb.h"
#include "../utils/symbol_parser_t.h"
#include "../time/calendar_time_t.h"
#include "../signal/market_data_t.h"
#include <thread>
#include <algorithm>
#include <iostream>
#include <mutex>
#include <cassert> 
#include <iomanip>

using namespace ploutus::exchange;

using ploutus::i::sender_i;
using ploutus::time::calendar_time_t;
using ploutus::protobuf::place_order_t;
using ploutus::protobuf::cancel_order_t;
using ploutus::protobuf::query_order_t;
using ploutus::protobuf::order_result_t;
using ploutus::protobuf::market_data_t;
using ploutus::protobuf::subscription_t;
using ploutus::protobuf::subscription_result_t;
using ploutus::protobuf::query_depth_result;
using ploutus::protobuf::query_instrument_result;
using ploutus::protobuf::query_commission_result;
using ploutus::protobuf::query_position_t;
using ploutus::protobuf::msg_t;
using ploutus::pricer::strategy::order_handler_t;
using ploutus::pricer::strategy::losswin_handler_t;
using ploutus::pricer::strategy::position_monitor_t;
using ploutus::utils::symbol_parser_t;
using ploutus::signal::signal_server_t;


using std::mutex;
using std::unique_lock;
using std::shared_ptr;
using std::string;
using std::cout;
using std::endl;

td_console_t::td_console_t(
    std::shared_ptr<i::sender_i> td):
    td_(td)
{
    assert(td_);
}

shared_ptr<td_console_t> td_console_t::new_console(
    shared_ptr<sender_i> trader)
{
    return shared_ptr<td_console_t>(new td_console_t(trader));
}

td_console_t::td_console_t(
    std::shared_ptr<ploutus::signal::signal_server_t> ss,
    std::shared_ptr<i::sender_i> td):
    td_(td),ss_(ss)
{
    assert(td_);
    assert(ss_);
}

shared_ptr<td_console_t> td_console_t::new_console(
    std::shared_ptr<ploutus::signal::signal_server_t> ss,
    std::shared_ptr<i::sender_i> trader)
{
    return shared_ptr<td_console_t>(new td_console_t(ss, trader));
}


void td_console_t::recv(const msg_t & msg)
{
    static mutex mtx;
    unique_lock<mutex> lock(mtx);
    if (msg.type==msg_t::ACK_SIG)
    {
        return;
    }
    else if(msg.type == msg_t::SUB_MKT)
    {
        return;
    }
    else if (msg.type==msg_t::ACK_MKT)
    {
        auto *s = static_cast<ploutus::signal::market_data_t*>(msg.buf);
        if(market_data_t.find(s->contract)==market_data_t.end())
        {
            market_data_t.insert({s->contract,s});
        }else
        {
            cout << "1111111111111111" << endl;
        }
        return;
    }
    else if (msg.type==msg_t::PUB_MKT)
    {
        if(flat)
        {   
            bool tmp = true;
            for(auto it = flatCode.begin();it!=flatCode.end();it++)
            {
                if(!it->second.done)
                {
                    tmp = false;
                    auto s = market_data_t.find(it->first);
                    if(s==market_data_t.end())
                    {
                        cout << "error " + it->first << endl;
                        assert(false);
                    }
                    if(s->second->max_price>0)
                    {
                        if(it->second.position>0)
                        {
                            cout << "<flatOrder>Here execute losswin_loss order " << it->first << endl;
                            place_losswin_loss_order(it->first,0-it->second.position,0,s->second->min_price);
                            it->second.done = true;
                        }else
                        {
                            cout << "<flatOrder>Here execute losswin_loss order " << it->first << endl;
                            place_losswin_loss_order(it->first,0-it->second.position,0,s->second->max_price);
                            it->second.done = true;
                        }
                    }
                }
            }
            if(tmp)
            {
                flat = false;
            }
        }
        if(change)
        {
            bool tmp = true;
            for(auto it = changeOrders.begin();it!=changeOrders.end();it++)
            {
                if(!it->second.done)
                {
                    tmp = false;
                    auto s = market_data_t.find(it->first);
                    if(s==market_data_t.end())
                    {
                        cout << "error " + it->first << endl;
                        assert(false);
                    }
                    if(s->second->max_price>0)
                    {
                        if(it->second.dir == LEFT)
                        {
                            if(it->second.volume >0)
                            {
                                cout << "<changeOrder>Here execute losswin_loss order " << it->first << " "  << it->second.volume << endl;
                                place_losswin_loss_order(it->first,0-it->second.volume,0,s->second->min_price);
                                it->second.done = true;
                            }
                            else
                            {
                                cout << "<changeOrder>Here execute losswin_loss order " << it->first  << " "  << it->second.volume << endl;
                                place_losswin_loss_order(it->first,0-it->second.volume,0,s->second->max_price);
                                it->second.done = true;
                            }
                        }
                        else
                        {
                            if(it->second.volume>0)
                            {
                                cout << "<changeOrder>Here execute losswin_loss order " << it->first  << " "  << it->second.volume << endl;
                                place_losswin_loss_order(it->first,0-it->second.volume,0,s->second->max_price);
                        
                            }
                            else
                            {
                                cout << "<changeOrder>Here execute losswin_loss order " << it->first  << " "  << it->second.volume << endl;
                                place_losswin_loss_order(it->first,0-it->second.volume,0,s->second->min_price);
                        
                            }
                        }

                    }

                }
            }
            if(tmp)
            {
                change = false;
            }
        }
        return;
    }
    else if (msg.type==msg_t::PUB_SIG)
    {
        //cout << "recv PUB_SIG msg" << endl;
    }
    else if (msg.type==msg_t::ORD_STS)
    {
        auto & result = *static_cast<order_result_t*>(msg.buf);
        cout<< "========= "
            << string(calendar_time_t::from_nano_since_epoch(result.timestamp()))
            << " =========" << endl;
        cout<< "Order: "
            << '<' << result.local_id() << ">(local) "
            << '<' << result.exchange_id() << ">(exchange)" << endl;
        cout<< "Status: ";
        switch(result.status())
        {
            case order_result_t::NEW:
                cout<< "NEW";
                break;
            case order_result_t::ACCEPT:
                cout<< "ACCEPT";
                break;
            case order_result_t::FILLED:
                cout<< "FILLED";
                break;
            case order_result_t::PARTIAL:
                cout<< "PARTIAL";
                break;
            case order_result_t::CANCEL:
                cout<< "CANCEL";
                break;
            case order_result_t::REJECT:
                cout<< "REJECT";
                break;
            default:
                cout<< "UNKOWN";
                break;
        }
        cout<< "(done: "<< result.done()<< ')'<< endl;
        cout<< "Price: "
            << std::fixed
            << std::setprecision(3)
            << result.price()
            << " Volume: "
            << result.volume()
            << " Reamin Volume: "
            << result.remain_volume()<< endl;
        cout<< "============================="<< endl;
        return;
    }
    else if (msg.type==msg_t::AKU_MKT)
    {
        cout << "TD_CONSOLE_T [unsubscribe market data]" << endl;
    }
    else if (msg.type==msg_t::AKU_SIG)
    {
        cout << "TD_CONSOLE_T [unsubscribe signals]" << endl;
    }
    else if (msg.type == msg_t::POS_STS)
    {
        auto & result = *static_cast<query_position_t*>(msg.buf);
        //cout<< "=========Query position result========"<< endl;
        cout << "contract\tpos\t\tx_enter" << endl;
        int size = result.info_size();
        for (int i= 0; i < size; i++)
        {
            cout << "contract "
                << result.info(i).contract()
                << "\t"
                << result.info(i).ydposition() + result.info(i).todayposition()
                << "\t"
                << result.info(i).opencost()
                << endl;
            if(flat)
            {
                if(result.info(i).todayposition()!=0)
                {
                    flatContract(result.info(i).contract(),result.info(i).todayposition());
                }
            }
        }
        return;
    }
    else if(msg.type == msg_t::DEPTH_STS)
    {
        auto & result = *static_cast<query_depth_result*>(msg.buf);
        cout<< "=========Query Depth result========"<< endl;
        int size = result.data_size();
        for (int i= 0; i < size; i++)
        {
            cout<< "contract: "
            << result.data(i).contract()
            << " openPrice: "
            << result.data(i).openprice()
            << " TradingDay: "
            << result.data(i).tradingday()
            << " Volume: "
            << result.data(i).volume()
            << " openInterest: "
            << result.data(i).openinterest()
            << " lastPrice: "
            << result.data(i).lastprice()
            << " preClosePrice: "
            << result.data(i).precloseprice()
            << " highestPrice: "
            << result.data(i).highestprice()
            << " lowestPrice: "
            << result.data(i).lowestprice()
            << " upperLimitPrice: "
            << result.data(i).upperlimitprice()
            << " lowerLimitPrice: "
            << result.data(i).lowerlimitprice()
            << endl;
        }
        cout<< "============================="<< endl;
        return;
    }
    else if(msg.type == msg_t::COMIS_STS)
    {
        auto & result = *static_cast<query_commission_result*>(msg.buf);
        cout<< "=========Query commission result========"<< endl;
        cout<< "contract:"
            << result.contract()
            << " succeed:"
            << result.succeed()
            << " openRatioByMoney: "
            << result.openratiobymoney()
            << " openRatioByVolume: "
            << result.openratiobyvolume()
            << " closeRatioByMoney: "
            << result.closeratiobymoney()
            << " closeRatioByVolume: "
            << result.closeratiobyvolume()
            << " closeTodayRatioByMoney: "
            << result.closetodayratiobymoney()
            << " closeTodayRatioByVolume: "
            << result.closetodayratiobyvolume()<< endl;
        cout<< "============================="<< endl;
        return;
    }
    else if (msg.type == msg_t::INSTR_STS)
    {
        auto & result = *static_cast<query_instrument_result*>(msg.buf);
        cout<< "=========Query Instrument result========"<< endl;
        int size = result.data_size();
        for (int i= 0; i < size; i++)
        {
            cout<< "contract: "
                << result.data(i).contract()
                << " openDate: "
                << result.data(i).opendate()
                << " expireDate: "
                << result.data(i).expiredate()
                << " startDelivDate: "
                << result.data(i).startdelivdate()
                << " volumeMultiple: "
                << result.data(i).volumemultiple()
                << " priceTick: "
                << result.data(i).pricetick()
                << " longMarginRatio: "
                << result.data(i).longmarginratio()
                << " shortMarginRatio: "
                << result.data(i).shortmarginratio()
                << endl;
        }
        cout<< "============================="<< endl;
        return;
    }
    else
    {
        cout << "TD_CONSOLE_T unexpected msg type" << endl;
        return;
    }
}

void td_console_t::place_order(
        const string & contract,
        double price,
        int64_t volume,
        int time_condition,
        int direction,
        int oper)
{
    place_order_t place;
    place.set_timestamp(
            calendar_time_t::local_time().nano_since_epoch());
    place.set_contract(contract);
    place.set_price(price);
    place.set_volume(volume);
    place.set_time_condition(static_cast<place_order_t::time_condition_t>(time_condition));
    place.set_direction(static_cast<place_order_t::direction_t>(direction));
    place.set_operation_type(static_cast<place_order_t::operation_type_t>(oper));
    msg_t msg = { msg_t::PLC_ORD, &place };
    td_->send(msg, shared_from_this());
}

void td_console_t::multithread_place_order(
        const string & contract,
        double price,
        int64_t volume,
        int time_condition,
        int direction,
        int threadNum,
        int oper)
{
    std::vector<std::thread>   multithread;
    for(int i = 0; i < threadNum; i++)
    {
        multithread.push_back(std::thread(&td_console_t::place_order,this, contract, price, volume, time_condition, direction, oper));
    }
    std::for_each(multithread.begin(), multithread.end(), [](std::thread & t){t.join();});
}

void td_console_t::cancel_order(
        uint64_t local_id,
        const std::string & exchange_id)
{
    cancel_order_t cancel;
    cancel.set_local_id(local_id);
    cancel.set_exchange_id(exchange_id);
    msg_t msg = { msg_t::ABT_ORD, &cancel };
    td_->send(msg, shared_from_this());
}
void td_console_t::query_order(
    const std::string & queryStr,
    const int &kind)
{
    query_order_t query;
    query.set_contract(queryStr);
    query.set_kind(query_order_t::type_t(kind));
    msg_t msg = { msg_t::QUE_ORD, &query};
    td_->send(msg, shared_from_this());
}

void td_console_t::send_contract(std::string contract, std::shared_ptr<i::receptor_i> recv)
{
    subscription_t subscription; 
    subscription.set_name(contract);
    subscription.set_is_local(true);
    msg_t msg = { msg_t::SUB_SYM, &subscription };
    ss_->send(msg, recv);
}

void td_console_t::flatContract(std::string contract, double volume)
{
    flatData s;
    s.position = volume;
    s.done = false;
    flatCode.insert({contract,s});
    add_contract(contract,"Flat", int(LOSSWIN));
}

void td_console_t::change_position(
    const std::string &str1,
    int64_t volume1,
    const std::string &str2,
    int64_t volume2)
{
    ChangeOrder left,right;
    left.volume = volume1;
    left.dir = LEFT;
    left.done = false;
    right.volume = volume2;
    right.dir = RIGHT;
    right.done = false;
    changeOrders.insert({str1, left});
    changeOrders.insert({str2, right});
    change = true;
    add_contract(str2,"SWITCH", int(LOSSWIN));
    add_contract(str2,"SWITCH", int(LOSSWIN));
}
void td_console_t::placeFlatOrder()
{
    flat = true;
    query_order("",3);
}

void td_console_t::add_contract(std::string contract, std::string tag, int type)
{
    assert(ss_);
    std::string symb = symbol_parser_t::get_symbol(contract);
    if( symb == "")
    {
        std::cout << "No such contract" << endl;
        assert(false);
    }
    if(losswins.find(contract)!=losswins.end())
    {
        return;
    }
    double ticksize = symbol_parser_t::get_ticksize(contract);
    if(type == ORDERHAND)
    {
        order_handler.reset(new order_handler_t(
                                contract,
                                tag,
                                ticksize, 
                                shared_ptr<position_monitor_t>(new position_monitor_t(contract)), td_, nullptr));
        send_contract(symb, order_handler);
        return;
    }
    std::shared_ptr<ploutus::pricer::strategy::losswin_handler_t> losswin_handler;
    std::shared_ptr<ploutus::pricer::strategy::order_handler_t> orderH;
    orderH.reset(new order_handler_t(contract, tag, ticksize, 
                                     shared_ptr<position_monitor_t>(new position_monitor_t(contract)), td_, nullptr));
    losswin_handler.reset(new losswin_handler_t(orderH));
    orderH->set_chain(losswin_handler, false);
    losswin_handler->set_chain(shared_from_this());
    losswins.insert({contract, losswin_handler});
    send_contract(symb, losswin_handler);
}
    
    
    
void td_console_t::gfd_limit_order(
    std::string contract,
    int64_t volume,
    double price)
{
    assert(ss_ && order_handler);
    order_handler->gfd_limit_order(calendar_time_t::local_time().nano_since_epoch(), volume, price);
}
void td_console_t::smart_market_order(
    std::string contract,
    int64_t volume)
{
    assert(ss_ && order_handler);
    order_handler->smart_market_order(calendar_time_t::local_time().nano_since_epoch(), volume);
}
void td_console_t::smart_limit_order(
    std::string contract,
    int64_t volume)
{
    assert(ss_ && order_handler);
    order_handler->smart_limit_order(calendar_time_t::local_time().nano_since_epoch(), volume);
}
void td_console_t::aggressive_limit_order(
    std::string contract,
    int64_t volume)
{
    assert(ss_ && order_handler);
    order_handler->aggressive_limit_order(calendar_time_t::local_time().nano_since_epoch(), volume);
}
void td_console_t::place_limit_order(
    std::string contract,
    int64_t volume,
    double price,
    int32_t time_cond)
{
    assert(ss_ && order_handler);
    order_handler->place_limit_order(calendar_time_t::local_time().nano_since_epoch(), volume, price, static_cast<place_order_t::time_condition_t>(time_cond));
}

void td_console_t::place_losswin_limit_order(
    std::string contract,
    int64_t volume,
    double target_price, 
    double profit_px,
    double loss_px)
{
    assert(ss_);
    std::cout << "profix_fx:" << profit_px << " loss_px:" << loss_px <<" target_price:"<< target_price << std::endl;
    auto it = losswins.find(contract);
    if(it == losswins.end())
    {
        return;
    } 
    it->second->place_limit_order(
        calendar_time_t::local_time().nano_since_epoch(),
        volume,
        target_price,
        profit_px,
        loss_px);
}

void td_console_t::place_losswin_market_order(
    std::string contract,
    int64_t volume, 
    double profit_px,
    double loss_px)
{
    assert(ss_);
    std::cout << "profit_px:" << profit_px << " loss_px:" << loss_px  << std::endl;
    auto it = losswins.find(contract);
    if(it == losswins.end())
    {
        return;
    } 
    it->second->place_market_order(
        calendar_time_t::local_time().nano_since_epoch(),
        volume,
        profit_px,
        loss_px);
}


void td_console_t::place_losswin_win_order(
    std::string contract,
    int64_t volume,
    double filled_price, 
    double profit_px,
    double loss_px)
{
    assert(ss_);
    std::cout << "profit_px:" << profit_px << " loss_px:" << loss_px <<" filled_price:"<< filled_price << std::endl;
    auto it = losswins.find(contract);
    if(it == losswins.end())
    {
        return;
    } 
    it->second->place_win_order(
        calendar_time_t::local_time().nano_since_epoch(),
        volume,
        filled_price,
        profit_px,
        loss_px);
}

void td_console_t::place_losswin_loss_order(
    std::string contract,
    int64_t volume,
    double filled_price, 
    double loss_px)
{
    assert(ss_);
    std::cout << "volume:" << volume << " loss_px:" << loss_px <<" filled_price:"<< filled_price << std::endl;
    auto it = losswins.find(contract);
    if(it == losswins.end())
    {
        return;
    } 
    it->second->place_loss_order(
        calendar_time_t::local_time().nano_since_epoch(),
        volume,
        filled_price,
        loss_px);
}
