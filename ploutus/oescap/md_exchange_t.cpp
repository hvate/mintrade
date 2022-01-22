/*
 * Copyright 2020 YanYun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author zdy
 */

#include "md_exchange_t.h"
#include "mds_api/parser/mds_protocol_parser.h"
#include "sutil/time/spk_times.h"
#include "mds_api/parser/json_parser/mds_json_parser.h"
#include "sutil/logger/spk_log.h"

#include <MdApi.h>
#include <ploutus/exchange/ftdc/md_exchange_imp_t.h>
#include <ploutus/log/logger_t.h>

#include <string>
#include <string.h>
#include <iostream>
#include <sstream>
#include <map>
#include <mutex>
#include <cassert>

using namespace oescap;
using namespace ploutus::exchange::ftdc;
using ploutus::protobuf::msg_t;
using namespace std;

namespace mds
{
    enum market_data_type_t
    {
        MDS_L1_SNAPSHOT,
        MDS_L2_SNAPSHOT,
        MDS_L2_BEST_ORDER,
        MDS_L2_ORDER,
        MDS_L2_TRADE,
        MDS_INDEX_SNAPSHOT
    };

    struct market_snapshot_t
    {
        double LastPrice;
        int64_t Volume = 0;
        double Turnover = 0;
        int64_t TotalVolume = 0;
        double TotalTurnover = 0;
        double PrevClosePx = 0;
        double BidPrice[10] = {0};
        int32_t BidNumberOfOrders[10] = {0};
        int64_t BidOrderQty[10] = {0};
        double OfferPrice[10] = {0};
        int32_t OfferNumberOfOrders[10] = {0};
        int64_t OfferOrderQty[10] = {0};
    };

    struct market_l2_snapshot_t
    {
        int32_t TotalBidQty;
        int32_t TotalOfferQty;
        int32_t WeightedAvgBidPrice;
        int32_t WeightedAvgOfferPrice;
        int32_t BidPriceLevel;
        int32_t OfferPriceLevel;
    };

    struct market_l2_best_order_t
    {
        int16_t NoBidOrders;
        int16_t NoOfferOrders;
        double BestBidPrice;
        double BestOfferPrice;
        int32_t BidOrderQty[50] = {0};
        int32_t OfferOrderQty[50] = {0};
    };

    struct market_l2_order_t
    {
        char Side[2];
        char OrderType[2];
        double Price;
        int32_t OrderQty;
        int32_t SeqNum;
    };
    
    struct market_l2_trade_t
    {
        char ExecType[2];
        double TradePrice;
        int32_t TradeQty;
        int64_t TradeMoney;
        int32_t SeqNum;
        int32_t BidSeqNum;
        int32_t OfferSeqNum;
    };
    
    struct mds_data_t
    {
        market_data_type_t DataType = MDS_INDEX_SNAPSHOT;
        char InstrumentID[64];
        char TradingDay[9] = {};
        char ActionDay[9] = {};
        char UpdateTime[9] = {};
        uint16_t UpdateMillisec = 0;
        market_snapshot_t SnapShot;
        market_l2_snapshot_t L2SnapShot;
        market_l2_best_order_t L2BestOrder;
        market_l2_order_t L2Order;
        market_l2_trade_t L2Trade;
    };
}

using namespace mds;

namespace ploutus
{
    namespace exchange
    {
        namespace ftdc
        {
            template<>
            struct to_core_market_data_t<mds_data_t>
            {
                void operator() (
                        market_data_t &to,
                        const mds_data_t & from,
                        uint64_t nano_since_epoch)
                {
                    to.set_contract(from.InstrumentID);
                    to.mutable_timestamps()->set_exchange(
                            calendar_time_t(
                                md_traits<mds_data_t>::to_date(from),
                                md_traits<mds_data_t>::to_time(from))
                            .nano_since_epoch());
                    to.mutable_timestamps()->set_dataserver(
                            nano_since_epoch);
                    to.set_tradingday(md_day_traits<mds_data_t>::to_trade_day(from));
                }
            };
            
            template<>
            struct to_market_data_t<mds_data_t> : public to_core_market_data_t<mds_data_t>
            {
                
                void operator() (
                        market_data_t &to,
                        const mds_data_t & from,
                        uint64_t nano_since_epoch)
                {
                    to.Clear();
                    to_core_market_data_t<mds_data_t>::operator()(to, from, nano_since_epoch);
                    auto type = from.DataType;
                    if (type == MDS_L1_SNAPSHOT)
                    {
                        to.set_lastprice(from.SnapShot.LastPrice);
                        to.set_total_volume(from.SnapShot.TotalVolume);
                        to.set_total_turnover(from.SnapShot.TotalTurnover);
                        to.set_volume(from.SnapShot.Volume);
                        to.set_turnover(from.SnapShot.Turnover);
                        to.set_prev_close_price(from.SnapShot.PrevClosePx);
                        if (to.bid_size() > 1) to.clear_bid();
                        if (to.ask_size() > 1) to.clear_ask();
                        for (int i = 0; i < 5; ++i)
                        {
                            auto bid = to.bid_size() > i ? to.mutable_bid(i) : to.add_bid();
                            bid->set_price(from.SnapShot.BidPrice[i]);
                            bid->set_volume(from.SnapShot.BidOrderQty[i]);
                            auto ask = to.ask_size() > i ? to.mutable_ask(i) : to.add_ask();
                            ask->set_price(from.SnapShot.OfferPrice[i]);
                            ask->set_volume(from.SnapShot.OfferOrderQty[i]);    
                        }
                    }
                    else if (type == MDS_L2_SNAPSHOT) 
                    {
                        to.set_lastprice(from.SnapShot.LastPrice);
                        to.set_total_volume(from.SnapShot.TotalVolume);
                        to.set_total_turnover(from.SnapShot.TotalTurnover);
                        to.set_volume(from.SnapShot.Volume);
                        to.set_turnover(from.SnapShot.Turnover);
                        to.set_prev_close_price(from.SnapShot.PrevClosePx);
                        if (to.bid_size() > 1) to.clear_bid();
                        if (to.ask_size() > 1) to.clear_ask();
                        to.mutable_l2_snapshot()->set_total_bid_qty(from.L2SnapShot.TotalBidQty);
                        to.mutable_l2_snapshot()->set_total_offer_qty(from.L2SnapShot.TotalOfferQty);
                        to.mutable_l2_snapshot()->set_weighted_avg_bidprice(from.L2SnapShot.WeightedAvgBidPrice);
                        to.mutable_l2_snapshot()->set_weighted_avg_offerprice(from.L2SnapShot.WeightedAvgOfferPrice);
                        to.mutable_l2_snapshot()->set_bidprice_level(from.L2SnapShot.BidPriceLevel);
                        to.mutable_l2_snapshot()->set_offerprice_level(from.L2SnapShot.OfferPriceLevel);

                        for (int i = 0; i < 10; ++i)
                        {
                            auto bid = to.bid_size() > i ? to.mutable_bid(i) : to.add_bid();
                            bid->set_price(from.SnapShot.BidPrice[i]);
                            bid->set_volume(from.SnapShot.BidOrderQty[i]);
                            bid->set_orders(from.SnapShot.BidNumberOfOrders[i]);
                            auto ask = to.ask_size() > i ? to.mutable_ask(i) : to.add_ask();
                            ask->set_price(from.SnapShot.OfferPrice[i]);
                            ask->set_volume(from.SnapShot.OfferOrderQty[i]);
                            ask->set_orders(from.SnapShot.OfferNumberOfOrders[i]);
                        }
                    }
                    else if (type == MDS_L2_BEST_ORDER)
                    {
                        to.set_lastprice(from.SnapShot.LastPrice);
                        to.set_volume(-1);
                        to.mutable_l2_best_order()->set_no_bid_orders(from.L2BestOrder.NoBidOrders);
                        to.mutable_l2_best_order()->set_no_offer_orders(from.L2BestOrder.NoOfferOrders);
                        to.mutable_l2_best_order()->set_best_bid_price(from.L2BestOrder.BestBidPrice);
                        to.mutable_l2_best_order()->set_best_offer_price(from.L2BestOrder.BestOfferPrice);
                        
                        auto best_order = to.l2_best_order();
                        if (best_order.bid_order_qty_size() > 1) best_order.clear_bid_order_qty();
                        if (best_order.offer_order_qty_size() > 1) best_order.clear_offer_order_qty();
                        for (int i = 0; i < 50; ++i) 
                        {
                            auto mutable_best_order = to.mutable_l2_best_order();
                            int size = best_order.bid_order_qty_size();
                            if (size > i)
                            {
                                mutable_best_order->set_bid_order_qty(i, from.L2BestOrder.BidOrderQty[i]);
                            }
                            else
                            {
                                mutable_best_order->add_bid_order_qty(from.L2BestOrder.BidOrderQty[i]);
                            }

                            size = best_order.offer_order_qty_size();
                            if (size > i)
                            {
                                mutable_best_order->set_offer_order_qty(i, from.L2BestOrder.OfferOrderQty[i]);
                            }
                            else
                            {
                                mutable_best_order->add_offer_order_qty(from.L2BestOrder.OfferOrderQty[i]);
                            }
                        }
                    }
                    else if (type == MDS_L2_ORDER)
                    {
                        to.set_lastprice(from.SnapShot.LastPrice);
                        to.set_volume(-1);
                        to.mutable_l2_order()->set_price(from.L2Order.Price);
                        to.mutable_l2_order()->set_order_qty(from.L2Order.OrderQty);
                        to.mutable_l2_order()->set_side(string(from.L2Order.Side));
                        to.mutable_l2_order()->set_order_type(string(from.L2Order.OrderType));
                        to.mutable_l2_order()->set_seq_num(from.L2Order.SeqNum);
                    }
                    else if (type == MDS_L2_TRADE)
                    {
                        to.set_lastprice(from.SnapShot.LastPrice);
                        to.set_volume(-1);
                        to.mutable_l2_trade()->set_trade_price(from.L2Trade.TradePrice);
                        to.mutable_l2_trade()->set_trade_qty(from.L2Trade.TradeQty);
                        to.mutable_l2_trade()->set_trade_money(from.L2Trade.TradeMoney);
                        to.mutable_l2_trade()->set_exec_type(string(from.L2Trade.ExecType));
                        to.mutable_l2_trade()->set_seq_num(from.L2Trade.SeqNum);
                        to.mutable_l2_trade()->set_bid_seq_num(from.L2Trade.BidSeqNum);
                        to.mutable_l2_trade()->set_offer_seq_num(from.L2Trade.OfferSeqNum);
                    }
                    else
                    {
                        to.set_lastprice(from.SnapShot.LastPrice);
                        to.set_volume(from.SnapShot.TotalVolume);
                        to.set_turnover(from.SnapShot.TotalTurnover);
                        to.set_prev_close_price(from.SnapShot.PrevClosePx);
                    }
                }
            };
        }
    }
}

namespace
{
    struct SBaseData
    {
        SMsgHeadT *pMsgHead;
        void *pRspBody;
        static constexpr int iSize = sizeof(SMsgHeadT *) + sizeof(void *);            
    };

    struct instr_field_t
    {
        char InstrumentID[32];
    };

    struct login_field_t
    {
        char BrokerID[64];
        char UserID[64];
        char Password[64];
    };

    struct loginrsp_field_t
    {
    };

    struct rsp_info_t
    {
        int ErrorID;
        char ErrorMsg[128];
    };
    
    class _api_t;

    class _spi_i
    {
        public:
            _spi_i() {}
            virtual void OnFrontConnected() = 0;
            virtual void OnRspUserLogin(
                    loginrsp_field_t *pRspUserLogin,
                    rsp_info_t *pRspInfo,
                    int nRequestID,
                    bool bIsLast) = 0;
            virtual void OnRspSubMarketData(
                    instr_field_t *pSpecificInstrument,
                    rsp_info_t *pRspInfo,
                    int nRequestID,
                    bool bIsLast) = 0;
            virtual void OnRtnDepthMarketData(mds_data_t *pDepthMarketData) = 0;
            virtual ~_spi_i() {}
            void enqueue_subscribe(instr_field_t instr)
            {
                {
                    unique_lock<mutex> lock(mutex_);
                    if (instr2total_volume_.find(string(instr.InstrumentID)+".10") != instr2total_volume_.end()
                        || instr2total_value_.find(string(instr.InstrumentID)+".10") != instr2total_value_.end()
                        || instr2total_volume_.find(string(instr.InstrumentID)+".20") != instr2total_volume_.end()
                        || instr2total_value_.find(string(instr.InstrumentID)+".20") != instr2total_value_.end())
                    {
                        return;
                    }
                    instr2total_volume_[string(instr.InstrumentID)+".10"] = 0;
                    instr2total_value_[string(instr.InstrumentID)+".10"] = 0;
                    instr2total_volume_[string(instr.InstrumentID)+".20"] = 0;
                    instr2total_value_[string(instr.InstrumentID)+".20"] = 0;
                }
            }
            bool volume_process(const string & instr, int64_t total_volume, int64_t & volume)
            {
                unique_lock<mutex> lock(mutex_);
                if (instr2total_volume_.find(instr) != instr2total_volume_.end())
                {
                    logger_t::verbose("found {}, total_volume {}", instr, total_volume);
                    if (instr2total_volume_[instr] == 0)
                    {
                        instr2total_volume_[instr] = total_volume;
                        return false;
                    }
                    logger_t::verbose("found twice {}", instr);
                    volume = total_volume - instr2total_volume_[instr];
                    instr2total_volume_[instr] = total_volume;
                    return true;
                }
                return false;
            }
            bool value_process(const string & instr, int64_t total_value, int64_t & value)
            {
                unique_lock<mutex> lock(mutex_);
                if (instr2total_value_.find(instr) != instr2total_value_.end())
                {
                    logger_t::verbose("found {}, total_value {}", instr, total_value);
                    if (instr2total_value_[instr] == 0)
                    {
                        instr2total_value_[instr] = total_value;
                        return false;
                    }
                    logger_t::verbose("found twice {}", instr);
                    value = total_value - instr2total_value_[instr];
                    instr2total_value_[instr] = total_value;
                    return true;
                }
                return false;
            }
            void remove_subscribe(const std::string & instr)
            {
                unique_lock<mutex> lock(mutex_);
                instr2total_volume_.erase(instr+".10");
                instr2total_value_.erase(instr+".10");
                instr2total_volume_.erase(instr+".20");
                instr2total_value_.erase(instr+".20");
            }
        private:
            friend class _api_t;
            void ProcessL1MarketData(MdsMktRspMsgBodyT* data)
            {
                auto stock = data->mktDataSnapshot.stock;
                auto head = data->mktDataSnapshot.head;
                mds_data_t md;
                md.DataType = MDS_L1_SNAPSHOT;
                string instr = string(stock.SecurityID);
                instr += static_cast<int>(head.exchId) == 1 ? ".SH" : ".SZ"; 
                strcpy(md.InstrumentID, instr.c_str());
                double RATIO = 10000.0;
                int64_t volume = 0;
                int64_t turnover = 0;
                int64_t total_volume = stock.TotalVolumeTraded;
                int64_t total_value = stock.TotalValueTraded;
                md.SnapShot.LastPrice = stock.TradePx / RATIO;
                md.SnapShot.PrevClosePx = stock.PrevClosePx / RATIO;
                md.SnapShot.TotalVolume = total_volume;
                md.SnapShot.TotalTurnover = total_value / RATIO;
                string sub_instr = instr + ".10";
                if (volume_process(sub_instr, total_volume, volume)) md.SnapShot.Volume = volume;
                if (value_process(sub_instr, total_value, turnover)) md.SnapShot.Turnover = turnover / RATIO;
                for (int i=0; i<=4; ++i)
                {
                    md.SnapShot.BidPrice[i] = stock.BidLevels[i].Price / RATIO;
                    md.SnapShot.BidOrderQty[i] = stock.BidLevels[i].OrderQty;
                    md.SnapShot.OfferPrice[i] = stock.OfferLevels[i].Price / RATIO;
                    md.SnapShot.OfferOrderQty[i] = stock.OfferLevels[i].Price;
                }
                auto day = head.tradeDate;
                auto time = head.updateTime;
                sprintf(md.TradingDay, "%d", day);
                sprintf(md.ActionDay, "%d", day);
                auto hour = time / 10000000;
                time = time % 10000000;
                auto min = time / 100000;
                time = time % 100000;
                auto sec = time / 1000;
                sprintf(md.UpdateTime, "%02d:%02d:%02d", hour, min, sec);
                md.UpdateMillisec = time % 1000;
                OnRtnDepthMarketData(&md);
                logger_t::verbose(
                        "inst: {},\n"
                        "price: {},\n"
                        "total_volume: {},\n"
                        "total_turnover: {},\n"
                        "volume: {},\n"
                        "turnover: {},\n"
                        "day: {},\n"
                        "time: {},\n"
                        "mili: {}\n",
                        md.InstrumentID,
                        md.SnapShot.LastPrice,
                        md.SnapShot.TotalVolume,
                        md.SnapShot.TotalTurnover,
                        md.SnapShot.Volume,
                        md.SnapShot.Turnover,
                        md.TradingDay,
                        md.UpdateTime,
                        md.UpdateMillisec);
            }
            
            void ProcessL2MarketData(MdsMktRspMsgBodyT* data)
            {
                auto stock = data->mktDataSnapshot.l2Stock;
                auto head = data->mktDataSnapshot.head;
                mds_data_t md;
                md.DataType = MDS_L2_SNAPSHOT;
                string instr = string(stock.SecurityID);
                instr += static_cast<int>(head.exchId) == 1 ? ".SH" : ".SZ"; 
                strcpy(md.InstrumentID, instr.c_str());
                double RATIO = 10000.0;
                int64_t volume = 0;
                int64_t turnover = 0;
                int64_t total_volume = stock.TotalVolumeTraded;
                int64_t total_value = stock.TotalValueTraded;
                md.SnapShot.LastPrice = stock.TradePx / RATIO;
                md.SnapShot.PrevClosePx = stock.PrevClosePx / RATIO;
                md.SnapShot.TotalVolume = total_volume;
                md.SnapShot.TotalTurnover = total_value / RATIO;
                string sub_instr = instr + ".20";
                if (volume_process(sub_instr, total_volume, volume)) md.SnapShot.Volume = volume;
                if (value_process(sub_instr, total_value, turnover)) md.SnapShot.Turnover = turnover / RATIO;
                
                md.L2SnapShot.TotalBidQty = stock.TotalBidQty;
                md.L2SnapShot.TotalOfferQty = stock.TotalOfferQty;
                md.L2SnapShot.WeightedAvgBidPrice = stock.WeightedAvgBidPx;
                md.L2SnapShot.WeightedAvgOfferPrice = stock.WeightedAvgOfferPx;
                md.L2SnapShot.BidPriceLevel = stock.BidPriceLevel;
                md.L2SnapShot.OfferPriceLevel = stock.OfferPriceLevel;
                for (int i = 0; i < 10; ++i)
                {
                    md.SnapShot.BidPrice[i] = stock.BidLevels[i].Price / RATIO;
                    md.SnapShot.BidNumberOfOrders[i] = stock.BidLevels[i].NumberOfOrders;
                    md.SnapShot.BidOrderQty[i] = stock.BidLevels[i].OrderQty;
                    md.SnapShot.OfferPrice[i] = stock.OfferLevels[i].Price / RATIO;
                    md.SnapShot.OfferNumberOfOrders[i] = stock.BidLevels[i].NumberOfOrders;
                    md.SnapShot.OfferOrderQty[i] = stock.BidLevels[i].OrderQty;
                }
                auto day = head.tradeDate;
                auto time = head.updateTime;
                sprintf(md.TradingDay, "%d", day);
                sprintf(md.ActionDay, "%d", day);
                auto hour = time / 10000000;
                time = time % 10000000;
                auto min = time / 100000;
                time = time % 100000;
                auto sec = time / 1000;
                sprintf(md.UpdateTime, "%02d:%02d:%02d", hour, min, sec);
                md.UpdateMillisec = time % 1000;
                OnRtnDepthMarketData(&md);
                logger_t::verbose(
                        "inst: {},\n"
                        "price: {},\n"
                        "total_volume: {},\n"
                        "total_turnover: {},\n"
                        "volume: {},\n"
                        "turnover: {},\n"
                        "day: {},\n"
                        "time: {},\n"
                        "mili: {}\n",
                        md.InstrumentID,
                        md.SnapShot.LastPrice,
                        md.SnapShot.TotalVolume,
                        md.SnapShot.TotalTurnover,
                        md.SnapShot.Volume,
                        md.SnapShot.Turnover,
                        md.TradingDay,
                        md.UpdateTime,
                        md.UpdateMillisec);
            }

            void ProcessL2BestOrderMarketData(MdsMktRspMsgBodyT* data)
            {
                auto stock = data->mktDataSnapshot.l2BestOrders;
                auto head = data->mktDataSnapshot.head;
                mds_data_t md;
                md.DataType = MDS_L2_BEST_ORDER;
                string instr = string(stock.SecurityID);
                instr += static_cast<int>(head.exchId) == 1 ? ".SH" : ".SZ"; 
                strcpy(md.InstrumentID, instr.c_str());
                double RATIO = 10000.0;
                md.L2BestOrder.BestBidPrice = stock.BestBidPrice / RATIO;
                md.L2BestOrder.BestOfferPrice = stock.BestOfferPrice / RATIO;
                md.L2BestOrder.NoBidOrders = stock.NoBidOrders;
                md.L2BestOrder.NoOfferOrders = stock.NoOfferOrders;
                for (int i=0; i<50; ++i)
                {
                    md.L2BestOrder.BidOrderQty[i] = stock.BidOrderQty[i];
                    md.L2BestOrder.OfferOrderQty[i] = stock.OfferOrderQty[i];    
                }
                auto day = head.tradeDate;
                auto time = head.updateTime;
                sprintf(md.TradingDay, "%d", day);
                sprintf(md.ActionDay, "%d", day);
                auto hour = time / 10000000;
                time = time % 10000000;
                auto min = time / 100000;
                time = time % 100000;
                auto sec = time / 1000;
                sprintf(md.UpdateTime, "%02d:%02d:%02d", hour, min, sec);
                md.UpdateMillisec = time % 1000;
                OnRtnDepthMarketData(&md);
                logger_t::verbose(
                        "inst: {},\n"
                        "day: {},\n"
                        "time: {},\n"
                        "mili: {}\n",
                        md.InstrumentID,
                        md.TradingDay,
                        md.UpdateTime,
                        md.UpdateMillisec);
            }

            void ProcessL2TradeMarketData(MdsMktRspMsgBodyT* data)
            {
                auto trade = data->trade;
                mds_data_t md;
                md.DataType = MDS_L2_TRADE;
                string instr = string(trade.SecurityID);
                instr += static_cast<int>(trade.exchId) == 1 ? ".SH" : ".SZ"; 
                strcpy(md.InstrumentID, instr.c_str());
                string execType = string(1, trade.ExecType);
                strcpy(md.L2Trade.ExecType, execType.c_str());
                
                double RATIO = 10000.0;
                md.L2Trade.TradePrice = trade.TradePrice / RATIO;
                md.L2Trade.TradeQty = trade.TradeQty;
                md.L2Trade.TradeMoney = trade.TradeMoney / RATIO;
                md.L2Trade.SeqNum = trade.ApplSeqNum;
                md.L2Trade.BidSeqNum = trade.BidApplSeqNum;

                auto day = trade.tradeDate;
                auto time = trade.TransactTime;
                sprintf(md.TradingDay, "%d", day);
                sprintf(md.ActionDay, "%d", day);
                auto hour = time / 10000000;
                time = time % 10000000;
                auto min = time / 100000;
                time = time % 100000;
                auto sec = time / 1000;
                sprintf(md.UpdateTime, "%02d:%02d:%02d", hour, min, sec);
                md.UpdateMillisec = time % 1000;
                OnRtnDepthMarketData(&md);
                logger_t::verbose(
                        "inst: {},\n"
                        "day: {},\n"
                        "time: {},\n"
                        "mili: {}\n",
                        md.InstrumentID,
                        md.TradingDay,
                        md.UpdateTime,
                        md.UpdateMillisec);
            }

            void ProcessL2OrderMarketData(MdsMktRspMsgBodyT* data)
            {
                auto order = data->order;
                mds_data_t md;
                md.DataType = MDS_L2_ORDER;
                string instr = string(order.SecurityID);
                instr += static_cast<int>(order.exchId) == 1 ? ".SH" : ".SZ"; 
                strcpy(md.InstrumentID, instr.c_str());
                
                string side = string(1, order.Side);
                strcpy(md.L2Order.Side, side.c_str());
                md.L2Order.SeqNum = order.ApplSeqNum;
                double RATIO = 10000.0;
                md.L2Order.Price = order.Price / RATIO;
                md.L2Order.OrderQty = order.OrderQty;

                auto day = order.tradeDate;
                auto time = order.TransactTime;
                sprintf(md.TradingDay, "%d", day);
                sprintf(md.ActionDay, "%d", day);
                auto hour = time / 10000000;
                time = time % 10000000;
                auto min = time / 100000;
                time = time % 100000;
                auto sec = time / 1000;
                sprintf(md.UpdateTime, "%02d:%02d:%02d", hour, min, sec);
                md.UpdateMillisec = time % 1000;
                OnRtnDepthMarketData(&md);
                logger_t::verbose(
                        "inst: {},\n"
                        "day: {},\n"
                        "time: {},\n"
                        "mili: {}\n",
                        md.InstrumentID,
                        md.TradingDay,
                        md.UpdateTime,
                        md.UpdateMillisec);
            }

            void ProcessIndexData(MdsMktRspMsgBodyT* data)
            {
                auto index = data->mktDataSnapshot.index;
                auto head = data->mktDataSnapshot.head;
                mds_data_t md;
                string instr = "i"+string(index.SecurityID);
                instr += static_cast<int>(head.exchId) == 1 ? ".SH" : ".SZ"; 
                strcpy(md.InstrumentID, instr.c_str());
                double RATIO = 10000.0;
                md.SnapShot.LastPrice = index.LastIdx / RATIO;
                md.SnapShot.PrevClosePx = index.PrevCloseIdx / RATIO;
                md.SnapShot.TotalVolume = index.TotalVolumeTraded;
                md.SnapShot.TotalTurnover = index.TotalValueTraded / RATIO;
                auto day = head.tradeDate;
                auto time = head.updateTime;
                sprintf(md.TradingDay, "%d", day);
                sprintf(md.ActionDay, "%d", day);
                auto hour = time / 10000000;
                time = time % 10000000;
                auto min = time / 100000;
                time = time % 100000;
                auto sec = time / 1000;
                sprintf(md.UpdateTime, "%02d:%02d:%02d", hour, min, sec);
                md.UpdateMillisec = time % 1000;
                OnRtnDepthMarketData(&md);
                logger_t::verbose(
                        "inst: {},\n"
                        "price: {},\n"
                        "volume: {},\n"
                        "day: {},\n"
                        "time: {},\n"
                        "mili: {}\n",
                        md.InstrumentID,
                        md.SnapShot.LastPrice,
                        md.SnapShot.TotalVolume,
                        md.TradingDay,
                        md.UpdateTime,
                        md.UpdateMillisec);
            }
        private:
            mutex mutex_;
            map<string, int64_t> instr2total_volume_;
            map<string, int64_t> instr2total_value_;
    };

    class _api_t
    {
        public:
            void OnMarketData(void *pdata)
            {
                //CUstpFtdcDepthMarketDataField *msg = static_cast<CUstpFtdcDepthMarketDataField*>(data);
                //spi_->OnRtnDepthMarketData(msg);
                SBaseData pBaseData;
                u_char *ptrOffset = static_cast<u_char *>(pdata);
                memset(&pBaseData, 0, sizeof(pdata));
                pBaseData.pMsgHead = reinterpret_cast<SMsgHeadT *>(ptrOffset);
                ptrOffset += sizeof(SMsgHeadT);
                pBaseData.pRspBody = ptrOffset;
                SBaseData* pData = &pBaseData;
                if(!pData || !pData->pMsgHead || !pData->pRspBody) {
                    logger_t::erro("empty data");
                    return;
                }
                MdsMktRspMsgBodyT* pRspMsg = static_cast<MdsMktRspMsgBodyT *>(pData->pRspBody);
                //MdsMktDataSnapshotHeadT *pHeader = nullptr;
                if(pData->pMsgHead->msgFlag != 0x50) {
                    logger_t::erro("empty data");
                    return;
                }
                switch (pData->pMsgHead->msgId)
                {
                    case MDS_MSGTYPE_MARKET_DATA_SNAPSHOT_FULL_REFRESH:
                        spi_->ProcessL1MarketData(pRspMsg);
                        break;
                    case MDS_MSGTYPE_L2_MARKET_DATA_SNAPSHOT:
                        //spi_->ProcessL2MarketData(pRspMsg);
                        break;
                    case MDS_MSGTYPE_L2_BEST_ORDERS_SNAPSHOT:
                        //spi_->ProcessL2BestOrderMarketData(pRspMsg);
                        break;
                    case MDS_MSGTYPE_L2_TRADE:
                        //spi_->ProcessL2TradeMarketData(pRspMsg);
                        break;
                    case MDS_MSGTYPE_L2_ORDER:
                        //spi_->ProcessL2OrderMarketData(pRspMsg);
                        break;
                    case MDS_MSGTYPE_OPTION_SNAPSHOT_FULL_REFRESH:
                    case MDS_MSGTYPE_INDEX_SNAPSHOT_FULL_REFRESH:
                        spi_->ProcessIndexData(pRspMsg);
                        break;
                    default:
                        return;
                }
            }
        public:
            _api_t(const string & exchange):
                exchange_(exchange)
            {
            }
            ~_api_t()
            {
            }
            void Init()
            {
                spi_->OnFrontConnected();
            }
            void RegisterSpi(_spi_i *pspi)
            {
                spi_ = pspi;
            }
            void RegisterFront(char *pszFrontAddress)
            {
                string ip = pszFrontAddress;
                string port = "";
                if (ip.substr(0, 6) == "udp://")
                {
                    ip = ip.substr(6);
                }
                auto pos = ip.find(':');
                if (pos != string::npos)
                {
                    port = ip.substr(pos + 1);
                }
                ip = ip.substr(0, pos);
                udp_addr_ = ip;
                filter_port_ = port;
            }

            int SubscribeMarketData(char **ppInstrumentID, int nCount)
            {
                for (int i = 0; i < nCount; ++i)
                {
                    instr_field_t instr;
                    strcpy(instr.InstrumentID, ppInstrumentID[i]);
                    rsp_info_t rsp{0};
                    strcpy(rsp.ErrorMsg, "ok");
                    spi_->enqueue_subscribe(instr);
                    spi_->OnRspSubMarketData(&instr, &rsp, 0, true);
                }
                return 0;
            }

            int UnSubscribeMarketData(char *ppInstrumentID[], int nCount)
            {
                return 0;
            }

            void Release()
            {
                delete this;
            }

            int ReqUserLogin(login_field_t *pReqUserLoginField, int nRequestID)
            {
                string interface = string(pReqUserLoginField->BrokerID);
                auto OnDataCb = bind(&_api_t::OnMarketData, this, placeholders::_1);
                //api_f_ = RegisterServer(udp_addr_, udp_port_, interface, OnDataCb);
                api_f_ = RegisterServer(interface, filter_port_, OnDataCb);
                rsp_info_t rsp_info{0, "success"};
                loginrsp_field_t login_rsp;
                spi_->OnRspUserLogin(&login_rsp, &rsp_info, 0, true);
                return 0;
            }
        private:
            _spi_i * spi_;
            string exchange_;
            string udp_addr_;
            string filter_port_;
            future<void> api_f_;
    };

    typedef md_exchange_imp_t<
        _api_t,
        _spi_i,
        login_field_t,
        loginrsp_field_t,
        instr_field_t,
        mds_data_t,
        rsp_info_t,
        to_market_data_t<mds_data_t>> _imp_t;
}

class md_exchange_t::exchange_imp_t: private _imp_t
{
    public:
        exchange_imp_t(
                const string & ip,
                const string & broker,
                const string & user,
                const string & password,
                const string & exchange,
                const size_t &thread) :
            _imp_t(ip, broker, user, password, thread, vector<uint32_t> { },
            vector<uint32_t> { }, [exchange]()
            {
                return new _api_t(exchange);
            })
        {
        }
        using _imp_t::send;
};

md_exchange_t::md_exchange_t(
        const string & ip,
        const string & broker,
        const string & user,
        const string & password,
        const string & exchange,
        const size_t &thread) :
    impl_(new exchange_imp_t(ip, broker, user, password, exchange, thread))
{
}

md_exchange_t::~md_exchange_t()
{
}

void md_exchange_t::send(msg_t & req, shared_ptr<receptor_i> recptor)
{
    return impl_->send(req, recptor);
}
