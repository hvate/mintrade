/* Copyright (c) 2016 Zhenyu Wu
 * All rights reserved.
 */
#ifndef __PLOUTUS_CONSOLE_TRADER_T__
#define __PLOUTUS_CONSOLE_TRADER_T__

#include "../i/sender_i.h"
#include "../i/receptor_i.h"
#include "protobuf/order_t.pb.h"
#include "../pricer/strategy/order_handler_t.h"
#include "../pricer/strategy/losswin_handler_t.h"
#include "../signal/signal_server_t.h"
#include "protobuf/query_t.pb.h"
#include "../signal/market_data_t.h"

#include <memory>
#include <string>
#include <mutex>

namespace ploutus
{
    namespace exchange
    {
        class td_console_t final :
            public i::receptor_i,
            public std::enable_shared_from_this<td_console_t>
        {
            private:
                td_console_t(std::shared_ptr<i::sender_i> td);
                td_console_t(
                    std::shared_ptr<ploutus::signal::signal_server_t> ss,
                    std::shared_ptr<i::sender_i> td);

            public:
                static std::shared_ptr<td_console_t> new_console(
                        std::shared_ptr<i::sender_i> trader);//只提供td的普通下单
                static std::shared_ptr<td_console_t> new_console(
                        std::shared_ptr<ploutus::signal::signal_server_t> ss,
                        std::shared_ptr<i::sender_i> trader);//提供ss和ts的下单
                virtual void recv(const protobuf::msg_t & msg) override final;
                void multithread_place_order(
                    const std::string & contract,
                    double price,
                    int64_t volume,
                    int time_condition,
                    int direction,
                    int threadNum,
                    int oper);//多线程下单
                void place_order(
                        const std::string & contract,
                        double price,
                        int64_t volume,
                        int time_condition,
                        int direction,
                        int oper = 0);//针对只提供td的情况下,进行限价单下单

                void cancel_order(
                        uint64_t local_id,
                        const std::string & exchange_id = "");//针对只提供td的情况下, 进行撤单, 需要提供本地id
                void gfd_limit_order(
                    std::string contract,
                    int64_t volume,
                    double price);//针对提供ts和ss的情况下,利用order_handler_t进行下单
                void smart_market_order(
                    std::string contract,
                    int64_t volume);//针对提供ts和ss的情况下,利用order_handler_t进行下单
                void smart_limit_order(
                    std::string contract,
                    int64_t volume);//针对提供ts和ss的情况下,利用order_handler_t进行下单
                void aggressive_limit_order(
                    std::string contract,
                    int64_t volume);//针对提供ts和ss的情况下,利用order_handler_t进行下单
                void place_limit_order(
                    std::string contract,
                    int64_t volume,
                    double price,
                    int32_t time_cond);//针对提供ts和ss的情况下,利用order_handler_t进行下单
                void add_contract(
                    std::string contract, 
                    std::string tag,
                    int type);//针对提供ts和ss的情况下, 如果希望利用order_handler_t进行下单,
                // 需要设置type ORDERHAND, 希望利用losswin_handle_t进行下单,则设置type 为LOSSWIN
                //在对合约进行操作之前,需要调用该函数,对合约进行订阅行情及其他准备工作
                void place_losswin_limit_order(
                    std::string contract,
                    int64_t volume,
                    double target_price, 
                    double profit_px,
                    double loss_px);//针对提供ts和ss的情况下, 利用losswin_handle_t下限价单
                void place_losswin_market_order(
                    std::string contract,
                    int64_t volume, 
                    double profit_px,
                    double loss_px);//针对提供ts和ss的情况下, 利用losswin_handle_t下市价单
                void place_losswin_win_order(
                    std::string contract,
                    int64_t volume,
                    double filled_price, 
                    double profit_px,
                    double loss_px);//针对提供ts和ss的情况下, 利用losswin_handle_t有仓位情况下,下止盈止损单
                void place_losswin_loss_order(
                    std::string contract,
                    int64_t volume,
                    double filled_price, 
                    double loss_px);//针对提供ts和ss的情况下, 利用losswin_handle_t有仓位情况下,下止损单
                void query_order(
                        const std::string & queryStr,
                        const int & kind);//查询订单
                void change_position(
                    const std::string &str1,
                    int64_t volume1,
                    const std::string &str2,
                    int64_t volume2);//换仓
                void placeFlatOrder();//平仓
                struct flatData//合约待平仓数据
                {
                    int position;//仓位
                    double price;//价格
                    bool done;// 该合约是否进入losswin的止损单流程
                };
                enum CHANGEDIRECT//标志换仓的合约所在的顺序,如changeorder(A, 1, B,1),则A的dir为LEFT, B的为RIGHT
                {
                    LEFT,
                    RIGHT
                };
                struct ChangeOrder
                {
                    int64_t volume;
                    CHANGEDIRECT dir;
                    bool done;// 该合约是否进入losswin的止损单流程
                };
                enum HANDLETYPE
                {
                    LOSSWIN,
                    ORDERHAND
                };
            private:
                void flatContract(
                    std::string contract, 
                    double volume);//
                bool flat;//收到行情时,据此判断,是否进入平仓过程, 平仓前设置为true, 所有合约下过止损单后,设置为false
                bool change;//收到行情时, 据此判断,是否进行换仓过程,换仓前设置为true, 所有合约下过止损单后,设置为false
                std::map<std::string, ChangeOrder> changeOrders;//保存待换仓的合约, 主要是先进入行情订阅阶段,收到行情后,才进行换仓过程, 用此结构保存待换仓的信息
                void send_contract(
                    std::string contract,
                    std::shared_ptr<i::receptor_i> recv);
                std::map<std::string, flatData> flatCode;
                std::shared_ptr<i::sender_i> td_;
                std::shared_ptr<ploutus::signal::signal_server_t> ss_;
                std::shared_ptr<ploutus::pricer::strategy::order_handler_t> order_handler;
                std::map<std::string, ploutus::signal::market_data_t *> market_data_t;
                std::map<std::string, std::shared_ptr<ploutus::pricer::strategy::losswin_handler_t>> losswins;
        };
    }
}

#endif
