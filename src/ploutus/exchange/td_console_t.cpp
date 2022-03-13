/*
 * Copyrights (c) 2016 Zhenyu Wu
 * All rights reserved.
 */
#include "td_console_t.h"
#include "src/ploutus/protobuf/msg_t.h"
#include "src/ploutus/time/calendar_time_t.h"
#include "src/ploutus/signal/market_data_t.h"
#include "src/ploutus/time/calendar_time_t.h"
#include "src/ploutus/utils/symbol_parser_t.h"
#include "src/ploutus/protobuf/market_data_t.pb.h"
#include "src/ploutus/protobuf/subscription_t.pb.h"

#include <mutex>
#include <thread>
#include <iomanip>
#include <iostream>
#include <assert.h> 
#include <algorithm>

using namespace ploutus::exchange;

using ploutus::i::sender_i;
using ploutus::protobuf::msg_t;
using ploutus::time::calendar_time_t;
using ploutus::utils::symbol_parser_t;
using ploutus::signal::signal_server_t;
using ploutus::protobuf::place_order_t;
using ploutus::protobuf::cancel_order_t;
using ploutus::protobuf::query_order_t;
using ploutus::protobuf::order_result_t;
using ploutus::protobuf::market_data_t;
using ploutus::protobuf::subscription_t;
using ploutus::protobuf::query_position_t;
using ploutus::protobuf::query_depth_result;
using ploutus::protobuf::subscription_result_t;
using ploutus::protobuf::query_instrument_result;
using ploutus::protobuf::query_commission_result;
using ploutus::pricer::strategy::order_handler_t;
using ploutus::pricer::strategy::losswin_handler_t;
using ploutus::pricer::strategy::position_monitor_t;

td_console_t::td_console_t(std::shared_ptr<i::sender_i> td)
    : td_(td)
{
    assert(td_);
}

std::shared_ptr<td_console_t> td_console_t::new_console(std::shared_ptr<sender_i> trader)
{
    return std::shared_ptr<td_console_t>(new td_console_t(trader));
}

td_console_t::td_console_t(std::shared_ptr<ploutus::signal::signal_server_t> ss, std::shared_ptr<i::sender_i> td)
    : td_(td), ss_(ss)
{
    assert(td_);
    assert(ss_);
}

std::shared_ptr<td_console_t> td_console_t::new_console(std::shared_ptr<ploutus::signal::signal_server_t> ss, std::shared_ptr<i::sender_i> trader)
{
    return std::shared_ptr<td_console_t>(new td_console_t(ss, trader));
}


void td_console_t::recv(const msg_t & msg)
{
    static std::mutex mtx;
    std::unique_lock<std::mutex> lock(mtx);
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
            std::cout << "1111111111111111" << std::endl;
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
                        std::cout << "error " + it->first << std::endl;
                        assert(false);
                    }

                    if(s->second->max_price>0)
                    {
                        if(it->second.position>0)
                        {
                            std::cout << "<flatOrder>Here execute losswin_loss order " << it->first << std::endl;
                            place_losswin_loss_order(it->first,0-it->second.position,0,s->second->min_price);
                            it->second.done = true;
                        }
                        else
                        {
                            std::cout << "<flatOrder>Here execute losswin_loss order " << it->first << std::endl;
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
                    if(s == market_data_t.end())
                    {
                        std::cout << "error " + it->first << std::endl;
                        assert(false);
                    }

                    if(s->second->max_price>0)
                    {
                        if(it->second.dir == LEFT)
                        {
                            if(it->second.volume >0)
                            {
                                std::cout << "<changeOrder>Here execute losswin_loss order " << it->first << " "  << it->second.volume << std::endl;
                                place_losswin_loss_order(it->first,0-it->second.volume,0,s->second->min_price);
                                it->second.done = true;
                            }
                            else
                            {
                                std::cout << "<changeOrder>Here execute losswin_loss order " << it->first  << " "  << it->second.volume << std::endl;
                                place_losswin_loss_order(it->first,0-it->second.volume,0,s->second->max_price);
                                it->second.done = true;
                            }
                        }
                        else
                        {
                            if(it->second.volume>0)
                            {
                                std::cout << "<changeOrder>Here execute losswin_loss order " << it->first  << " "  << it->second.volume << std::endl;
                                place_losswin_loss_order(it->first,0-it->second.volume,0,s->second->max_price);
                        
                            }
                            else
                            {
                                std::cout << "<changeOrder>Here execute losswin_loss order " << it->first  << " "  << it->second.volume << std::endl;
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
        std::cout << "recv PUB_SIG msg" << std::endl;
    }
    else if (msg.type==msg_t::ORD_STS)
    {
        auto & result = *static_cast<order_result_t*>(msg.buf);
        std::cout<< "========= "
            << std::string(calendar_time_t::from_nano_since_epoch(result.timestamp()))
            << " =========" << std::endl;
        std::cout<< "Order: "
            << '<' << result.local_id() << ">(local) "
            << '<' << result.exchange_id() << ">(exchange)" << std::endl;
        std::cout<< "Status: ";
        switch(result.status())
        {
            case order_result_t::NEW:
                std::cout<< "NEW";
                break;
            case order_result_t::ACCEPT:
                std::cout<< "ACCEPT";
                break;
            case order_result_t::FILLED:
                std::cout<< "FILLED";
                break;
            case order_result_t::PARTIAL:
                std::cout<< "PARTIAL";
                break;
            case order_result_t::CANCEL:
                std::cout<< "CANCEL";
                break;
            case order_result_t::REJECT:
                std::cout<< "REJECT";
                break;
            default:
                std::cout<< "UNKOWN";
                break;
        }
        std::cout<< "(done: "<< result.done()<< ')'<< std::endl;
        std::cout<< "Price: "
            << std::fixed
            << std::setprecision(3)
            << result.price()
            << " Volume: "
            << result.volume()
            << " Reamin Volume: "
            << result.remain_volume()<< std::endl;
        std::cout<< "============================="<< std::endl;
        return;
    }
    else if (msg.type==msg_t::AKU_MKT)
    {
        std::cout << "TD_CONSOLE_T [unsubscribe market data]" << std::endl;
    }
    else if (msg.type==msg_t::AKU_SIG)
    {
        std::cout << "TD_CONSOLE_T [unsubscribe signals]" << std::endl;
    }
    else if (msg.type == msg_t::POS_STS)
    {
        auto & result = *static_cast<query_position_t*>(msg.buf);
        std::cout<< "=========Query position result========"<< std::endl;
        std::cout << "contract\tpos\t\tx_enter" << std::endl;
        int size = result.info_size();
        for (int i= 0; i < size; i++)
        {
            std::cout << "contract "
                << result.info(i).contract()
                << "\t"
                << result.info(i).ydposition() + result.info(i).todayposition()
                << "\t"
                << result.info(i).opencost()
                << std::endl;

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
        std::cout<< "=========Query Depth result========"<< std::endl;
        int size = result.data_size();
        for (int i= 0; i < size; i++)
        {
            std::cout<< "contract: "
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
            << std::endl;
        }
        std::cout<< "============================="<< std::endl;
        return;
    }
    else if(msg.type == msg_t::COMIS_STS)
    {
        auto & result = *static_cast<query_commission_result*>(msg.buf);
        std::cout<< "=========Query commission result========"<< std::endl;
        std::cout<< "contract:"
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
            << result.closetodayratiobyvolume()<< std::endl;
        std::cout<< "============================="<< std::endl;
        return;
    }
    else if (msg.type == msg_t::INSTR_STS)
    {
        auto & result = *static_cast<query_instrument_result*>(msg.buf);
        std::cout<< "=========Query Instrument result========"<< std::endl;
        int size = result.data_size();
        for (int i= 0; i < size; i++)
        {
            std::cout<< "contract: "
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
                << std::endl;
        }
        std::cout<< "============================="<< std::endl;
        return;
    }
    else
    {
        std::cout << "TD_CONSOLE_T unexpected msg type" << std::endl;
        return;
    }
}

void td_console_t::place_order(const std::string & contract, double price, int64_t volume, int time_condition, int direction, int oper)
{
    place_order_t place;
    place.set_timestamp(calendar_time_t::local_time().nano_since_epoch());
    place.set_contract(contract);
    place.set_price(price);
    place.set_volume(volume);
    place.set_time_condition(static_cast<place_order_t::time_condition_t>(time_condition));
    place.set_direction(static_cast<place_order_t::direction_t>(direction));
    place.set_operation_type(static_cast<place_order_t::operation_type_t>(oper));
    msg_t msg = { msg_t::PLC_ORD, &place };
    td_->send(msg, shared_from_this());
}

void td_console_t::multithread_place_order(const std::string& contract, double price, int64_t volume, int time_condition, int direction, int threadNum, int oper)
{
    std::vector<std::thread> multithread;
    for(int i = 0; i < threadNum; i++)
    {
        multithread.push_back(std::thread(&td_console_t::place_order,this, contract, price, volume, time_condition, direction, oper));
    }
    std::for_each(multithread.begin(), multithread.end(), [](std::thread & t){t.join();});
}

void td_console_t::cancel_order(uint64_t local_id, const std::string & exchange_id)
{
    cancel_order_t cancel;
    cancel.set_local_id(local_id);
    cancel.set_exchange_id(exchange_id);
    msg_t msg = { msg_t::ABT_ORD, &cancel };
    td_->send(msg, shared_from_this());
}

void td_console_t::query_order(const std::string& queryStr, const int &kind)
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

void td_console_t::change_position(const std::string &str1, int64_t volume1, const std::string &str2, int64_t volume2)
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
    std::string symb = symbol_parser_t::get_symbol(contract);
    if( symb == "")
    {
        std::cout << "No such contract" << std::endl;
    }

    if(losswins.find(contract)!=losswins.end())
    {
        return;
    }

    double ticksize = symbol_parser_t::get_ticksize(contract);
    if(type == ORDERHAND)
    {
        order_handler.reset(new order_handler_t(contract, tag, ticksize, std::shared_ptr<position_monitor_t>(new position_monitor_t(contract)), td_, nullptr));
        send_contract(symb, order_handler);
        return;
    }
    std::shared_ptr<ploutus::pricer::strategy::losswin_handler_t> losswin_handler;
    std::shared_ptr<ploutus::pricer::strategy::order_handler_t> orderH;
    orderH.reset(new order_handler_t(contract, tag, ticksize, std::shared_ptr<position_monitor_t>(new position_monitor_t(contract)), td_, nullptr));
    losswin_handler.reset(new losswin_handler_t(orderH));
    orderH->set_chain(losswin_handler, false);
    losswin_handler->set_chain(shared_from_this());
    losswins.insert({contract, losswin_handler});
    send_contract(symb, losswin_handler);
}
    
    
    
void td_console_t::gfd_limit_order(std::string contract, int64_t volume, double price)
{
    assert(ss_ && order_handler);
    order_handler->gfd_limit_order(calendar_time_t::local_time().nano_since_epoch(), volume, price);
}

void td_console_t::smart_market_order(std::string contract, int64_t volume)
{
    assert(ss_ && order_handler);
    order_handler->smart_market_order(calendar_time_t::local_time().nano_since_epoch(), volume);
}

void td_console_t::smart_limit_order(std::string contract, int64_t volume)
{
    assert(ss_ && order_handler);
    order_handler->smart_limit_order(calendar_time_t::local_time().nano_since_epoch(), volume);
}

void td_console_t::aggressive_limit_order(std::string contract, int64_t volume)
{
    assert(ss_ && order_handler);
    order_handler->aggressive_limit_order(calendar_time_t::local_time().nano_since_epoch(), volume);
}

void td_console_t::place_limit_order(std::string contract, int64_t volume, double price, int32_t time_cond)
{
    assert(ss_ && order_handler);
    order_handler->place_limit_order(calendar_time_t::local_time().nano_since_epoch(), volume, price, static_cast<place_order_t::time_condition_t>(time_cond));
}

void td_console_t::place_losswin_limit_order(std::string contract, int64_t volume, double target_price, double profit_px, double loss_px)
{
    assert(ss_);
    std::cout << "profix_fx:" << profit_px << " loss_px:" << loss_px <<" target_price:"<< target_price << std::endl;
    auto it = losswins.find(contract);
    if(it == losswins.end())
    {
        return;
    } 
    it->second->place_limit_order(calendar_time_t::local_time().nano_since_epoch(), volume, target_price, profit_px, loss_px);
}

void td_console_t::place_losswin_market_order(std::string contract, int64_t volume, double profit_px, double loss_px)
{
    assert(ss_);
    std::cout << "profit_px:" << profit_px << " loss_px:" << loss_px  << std::endl;
    auto it = losswins.find(contract);
    if(it == losswins.end())
    {
        return;
    } 
    it->second->place_market_order(calendar_time_t::local_time().nano_since_epoch(), volume, profit_px, loss_px);
}


void td_console_t::place_losswin_win_order(std::string contract, int64_t volume, double filled_price, double profit_px, double loss_px)
{
    assert(ss_);
    std::cout << "profit_px:" << profit_px << " loss_px:" << loss_px <<" filled_price:"<< filled_price << std::endl;
    auto it = losswins.find(contract);
    if(it == losswins.end())
    {
        return;
    } 
    it->second->place_win_order(calendar_time_t::local_time().nano_since_epoch(), volume, filled_price, profit_px, loss_px);
}

void td_console_t::place_losswin_loss_order(std::string contract, int64_t volume, double filled_price, double loss_px)
{
    assert(ss_);
    std::cout << "volume:" << volume << " loss_px:" << loss_px <<" filled_price:"<< filled_price << std::endl;
    auto it = losswins.find(contract);
    if(it == losswins.end())
    {
        return;
    } 
    it->second->place_loss_order(calendar_time_t::local_time().nano_since_epoch(), volume, filled_price, loss_px);
}
