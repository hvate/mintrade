/*
 * Copyright 2018 YanYun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Zyan Wu
 */

#include "md_exchange_t.h"

#include "REMDApi.h"
#include "REMDApiStruct.h"

#include <ploutus/exchange/ftdc/md_exchange_imp_t.h>
#include <ploutus/log/logger_t.h>

#include <string>
#include <iostream>
#include <map>
#include <mutex>
#include <cassert>

using namespace remd;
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
    
	const string RemdErrDesc(REMD_ERROR err) 
	{
        switch (err) 
        {
            case REMD_ERR_UNKOWN:
                return "REMD_ERR_UNKOWN";
            case REMD_ERR_INITIALIZE_FAILURE:
                return "REMD_ERR_INITIALIZE_FAILURE";
            case REMD_ERR_NETWORK_ERROR:
                return "REMD_ERR_NETWORK_ERROR";
            case REMD_ERR_INVALID_PARAMS:
                return "REMD_ERR_INVALID_PARAMS";
            case REMD_ERR_VERIFY_FAILURE:
                return "REMD_ERR_VERIFY_FAILURE";
            case REMD_ERR_NO_AUTHORIZED_MARKET:
                return "REMD_ERR_NO_AUTHORIZED_MARKET";
            case REMD_ERR_NO_CODE_TABLE:
                return "REMD_ERR_NO_CODE_TABLE";
            case REMD_ERR_IN_REBUILDING:
                return "REMD_ERR_IN_REBUILDING";
            case REMD_ERR_SUCCESS:
                return "REMD_ERR_SUCCESS";
            default:
                return "REMD_ERR_UNKOWN_UNKOWN";
        }
    }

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
            void ProcessIndexData(void *data)
            {
                REMD_IndexSnapShot *index = static_cast<decltype(index)>(data);
                mds_data_t md;
                string exchange = index->nMarket == '1' ? ".SH" : ".SZ";
                string instr = "i"+string(index->szCode)+exchange;
                strcpy(md.InstrumentID, instr.c_str());
                double RATIO = 10000.0;
                md.SnapShot.LastPrice = index->nLastIndex / RATIO;
                md.SnapShot.TotalVolume = index->iTotalVolume;
                // turnover不用除以ratio，和sipui一样
                md.SnapShot.TotalTurnover = index->iTurnover;
                //md.SnapShot.PrevClosePx = index->nPreCloseIndex / RATIO;

                sprintf(md.TradingDay, "%d", index->nTradingDay);
                sprintf(md.ActionDay, "%d", index->nActionDay);
                auto time = index->nTime;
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

            void ProcessL2SnapData(void *data)
            {
                REMD_SecuritySnapShot *ss = static_cast<decltype(ss)>(data);
                mds_data_t md;
                md.DataType = MDS_L2_SNAPSHOT;
                string exchange = ss->nMarket == '1' ? ".SH" : ".SZ";
                strcpy(md.InstrumentID, (string(ss->szCode)+exchange).c_str());
                double RATIO = 10000.0;
                int64_t volume = 0;
                int64_t turnover = 0;
                md.SnapShot.LastPrice = ss->nMatch / RATIO;
                md.SnapShot.TotalVolume = ss->iVolume;
                md.SnapShot.TotalTurnover = ss->iTurnover;
                //md.SnapShot.PrevClosePx = ss->nPreClose / RATIO;
                string sub_instr = string(ss->szCode) + exchange + ".20";
                if (volume_process(sub_instr, ss->iVolume, volume)) md.SnapShot.Volume = volume;
                if (value_process(sub_instr, ss->iTurnover, turnover)) md.SnapShot.Turnover = turnover / RATIO;

                md.L2SnapShot.TotalBidQty = ss->nTotalBidVol;
                md.L2SnapShot.TotalOfferQty = ss->nTotalAskVol;
                md.L2SnapShot.WeightedAvgBidPrice = ss->nWeightedAvgBidPrice;
                md.L2SnapShot.WeightedAvgOfferPrice = ss->nWeightedAvgAskPrice;
                md.L2SnapShot.BidPriceLevel = 0;
                md.L2SnapShot.OfferPriceLevel = 0;
                for (int i=0; i<10; ++i)
                {
                    md.SnapShot.BidPrice[i] = ss->nBidPrice[i] / RATIO;
                    md.SnapShot.BidNumberOfOrders[i] = 0;
                    md.SnapShot.BidOrderQty[i] = ss->nBidVol[i];
                    md.SnapShot.OfferPrice[i] = ss->nAskPrice[i] / RATIO;
                    md.SnapShot.OfferNumberOfOrders[i] = 0;
                    md.SnapShot.OfferOrderQty[i] = ss->nAskVol[i];
                }

                sprintf(md.TradingDay, "%d", ss->nTradingDay);
                sprintf(md.ActionDay, "%d", ss->nActionDay);
                auto time = ss->nTime;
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

            void ProcessOrderDetail(void *data)
            {
                REMD_OrderDetail *od = static_cast<decltype(od)>(data);
                mds_data_t md;
                md.DataType = MDS_L2_ORDER;
                string exchange = od->nMarket == '1' ? ".SH" : ".SZ";
                strcpy(md.InstrumentID, (string(od->szCode)+exchange).c_str());
                strcpy(md.L2Order.Side, string(1, od->nOrderSide).c_str());
                strcpy(md.L2Order.OrderType, string(1, od->nOrderType).c_str());
                md.L2Order.SeqNum = od->nOrder;
                double RATIO = 10000.0;
                md.L2Order.Price = od->nPrice / RATIO;
                md.L2Order.OrderQty = od->nVolume;

                sprintf(md.TradingDay, "%d", od->nActionDay);
                sprintf(md.ActionDay, "%d", od->nActionDay);
                auto time = od->nTime;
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

            void ProcessTradeDetail(void *data)
            {
                REMD_TradeDetail *td = static_cast<decltype(td)>(data);
                mds_data_t md;
                md.DataType = MDS_L2_TRADE;
                double RATIO = 10000.0;
                string exchange = td->nMarket == '1' ? ".SH" : ".SZ";
                strcpy(md.InstrumentID, (string(td->szCode)+exchange).c_str());
                strcpy(md.L2Trade.ExecType, string(1, td->nExecType).c_str());
                md.L2Trade.TradePrice = td->nPrice / RATIO;
                md.L2Trade.TradeQty = td->nVolume;
                md.L2Trade.TradeMoney = td->nTurnover / RATIO;
                md.L2Trade.SeqNum = td->nIndex;
                md.L2Trade.BidSeqNum = td->nBidOrder;
                md.L2Trade.OfferSeqNum = td->nAskOrder;

                sprintf(md.TradingDay, "%d", td->nActionDay);
                sprintf(md.ActionDay, "%d", td->nActionDay);
                auto time = td->nTime;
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

            void ProcessOrderQueue(void *data)
            {
                REMD_OrderQueue *oq = static_cast<decltype(oq)>(data);
                mds_data_t md;
                md.DataType = MDS_L2_BEST_ORDER;
                string exchange = oq->nMarket == '1' ? ".SH" : ".SZ";
                strcpy(md.InstrumentID, (string(oq->szCode)+exchange).c_str());
                double RATIO = 10000.0;
                if (oq->nSide == 'B')
                {
                    for (int i = 0; i < oq->nABItems; ++i) {
                        md.L2BestOrder.BidOrderQty[i] = oq->nABVolume[i];
                    }
                    md.L2BestOrder.BestBidPrice = oq->nPrice / RATIO;
                    md.L2BestOrder.NoBidOrders = oq->nOrders;
                }
                else if (oq->nSide == 'S')
                {
                    for (int i = 0; i < oq->nABItems; ++i) {
                        md.L2BestOrder.OfferOrderQty[i] = oq->nABVolume[i];
                    }
                    md.L2BestOrder.BestOfferPrice = oq->nPrice / RATIO;
                    md.L2BestOrder.NoOfferOrders = oq->nOrders;
                }
                sprintf(md.TradingDay, "%d", oq->nTradingDay);
                sprintf(md.ActionDay, "%d", oq->nActionDay);
                auto time = oq->nTime;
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

        private:
            mutex mutex_;
            map<string, int64_t> instr2total_volume_;
            map<string, int64_t> instr2total_value_;
    };

    class _api_t
    {
        public:
            static void DataHandle(REMDHandle h, const REMD_MSG* msg) 
            {
                void *data = nullptr;
                assert(h && msg && msg->pData);
                switch (msg->nDataType)
                {
                    case REMD_DATA_INDEX:
                        spi_->ProcessIndexData(msg->pData);
                        break;
                    case REMD_DATA_SECURITY:
                        spi_->ProcessL2SnapData(msg->pData);
                        break;
                    case REMD_DATA_TRADE_DETAIL:
                        spi_->ProcessTradeDetail(msg->pData);
                        break;
                    case REMD_DATA_ORDER_DETAIL:
                        spi_->ProcessOrderDetail(msg->pData);
                        break;
                    case REMD_DATA_ORDER_QUEUE:
                        spi_->ProcessOrderQueue(msg->pData);
                        break;
                    default:
                        //TODO
                        break;
                }
            }

            static void SystemHandle(REMDHandle h, const REMD_MSG* msg)
            {
                REMD_ConnectResult *pConnect = nullptr;
                REMD_Disconnect *pDisconnect = nullptr;
                REMD_LoginResult *pLogin = nullptr;
                //REMD_CodeTableResult *pCode = nullptr;
                REMD_RebuildResult *pRebuild = nullptr;
                rsp_info_t rsp_info;
                loginrsp_field_t login_rsp;
                assert(h && msg && msg->pData);
                switch (msg->nDataType) 
                {
                    case REMD_SYS_UDP_REALTIME_TIMEOUT:
                        pConnect = static_cast<decltype(pConnect)>(msg->pData);
                        logger_t::warn("remd sys udp realtime timeout, svr_addr: {}, svr_port: {}, result: {}", string(pConnect->szAddress), pConnect->nPort, pConnect->nConnectResult);
                        break;
                    case REMD_SYS_TCP_RETRANSMIT_CONNECTED:
                        pConnect = static_cast<decltype(pConnect)>(msg->pData);
                        logger_t::warn("remd sys tcp retransmit connected, svr_addr: {}, svr_port: {}, result: {}", string(pConnect->szAddress), pConnect->nPort, pConnect->nConnectResult);
                        //spi_->OnFrontConnected();
                        break;
                    case REMD_SYS_TCP_RETRANSMIT_DISCONNECTED:
                        pDisconnect = static_cast<decltype(pDisconnect)>(msg->pData);
                        logger_t::warn("remd sys tcp retransmit connected, svr_addr: {}, svr_port: {}", string(pDisconnect->szAddress), pDisconnect->nPort);
                        break;
                    case REMD_SYS_SERVER_LOGIN:
                        pLogin = static_cast<decltype(pLogin)>(msg->pData);
                        logger_t::info("remd sys server login, svr_addr: {}, svr_port: {}, result: {}", string(pLogin->szAddress), pLogin->nPort, pLogin->nLoginResult);
                        rsp_info.ErrorID = pLogin->nLoginResult;
                        strcpy(rsp_info.ErrorMsg, string(pLogin->szInfo).c_str());
                        spi_->OnRspUserLogin(&login_rsp, &rsp_info, 0, true);
                        break;
                    case REMD_SYS_CODE_TABLE_UPDATED:
                        logger_t::info("remd sys code table update");
                        break;
                    case REMD_SYS_DATA_REBUILD:
                        pRebuild = static_cast<decltype(pRebuild)>(msg->pData);
                        logger_t::info("remd sys data rebuild, start: {}, end: {}, status: {}", pRebuild->Start, pRebuild->End, pRebuild->Status);
                        break;
                    default:
                        logger_t::warn("invalid system data type");
                        assert(false);
                        break;
                }
            }
        public:
            _api_t(const string & exchange):
                exchange_(exchange)
            {
            }
            ~_api_t()
            {
                REMD_Close(handle_);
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
                if (ip.substr(0, 6) == "tcp://")
                {
                    ip = ip.substr(6);
                }
                auto pos = ip.find(':');
                if (pos != string::npos)
                {
                    port = ip.substr(pos + 1);
                }
                ip = ip.substr(0, pos);
                tcp_addr_ = ip;
                tcp_port_ = stoi(port);
            }

            int SubscribeMarketData(char **ppInstrumentID, int nCount)
            {
                string stock_string;
                string index_string;
                for (int i = 0; i < nCount; ++i)
                {
                    size_t start = 0;
                    string * list = &stock_string;
                    if (ppInstrumentID[i][0] == 'i')
                    {
                        start = 1;
                        list = &index_string;
                    }
                    if (list->empty())
                    {
                        *list = &ppInstrumentID[i][start];
                        continue;
                    }
                    *list += ";";
                    *list += &ppInstrumentID[i][start];
                }
                logger_t::info("stock_string: {}", stock_string);
                logger_t::info("index_string: {}", index_string);
                REMD_ERROR result = REMD_ERR_SUCCESS;
                if (!stock_string.empty())
                {
                    result = REMD_UpdateSubscription(handle_, REMD_ADD, stock_string.c_str());
                    logger_t::info("subscribe stock by string result: {}", result);
                    result = REMD_UpdateSubscription(handle_, REMD_DEL, "510050.sh;");
                    logger_t::info("delete origin subscribe : {}", result);
                }
                if (!index_string.empty())
                {
                    result = REMD_UpdateSubscription(handle_, REMD_ADD, index_string.c_str());
                    logger_t::info("subscribe index by string result: {}", result);
                }
                for (int i = 0; i < nCount; ++i)
                {
                    instr_field_t instr;
                    strcpy(instr.InstrumentID, ppInstrumentID[i]);
                    rsp_info_t rsp{result};
                    strcpy(rsp.ErrorMsg, RemdErrDesc(result).c_str());
                    spi_->enqueue_subscribe(instr);
                    spi_->OnRspSubMarketData(&instr, &rsp, 0, true);
                }
                return 0;
            }

            int UnSubscribeMarketData(char *ppInstrumentID[], int nCount)
            {
                string stock_string;
                string index_string;
                for (int i = 0; i < nCount; ++i)
                {
                    size_t start = 0;
                    string * list = &stock_string;
                    if (ppInstrumentID[i][0] == 'i')
                    {
                        start = 1;
                        list = &index_string;
                    }
                    if (list->empty())
                    {
                        *list = &ppInstrumentID[i][start];
                        continue;
                    }
                    *list += "; ";
                    *list += &ppInstrumentID[i][start];
                }
                bool result = true;
                if (!stock_string.empty())
                {
                    result = REMD_UpdateSubscription(handle_, REMD_DEL, stock_string.c_str());
                }
                if (!index_string.empty())
                {
                    result = REMD_UpdateSubscription(handle_, REMD_DEL, index_string.c_str());
                }
                if (result)
                {
                    for (int i = 0; i < nCount; ++i)
                    {
                        spi_->remove_subscribe(ppInstrumentID[i]);
                    }
                }
                return 0;
            }

            void Release()
            {
                delete this;
            }

            int ReqUserLogin(login_field_t *pReqUserLoginField, int nRequestID)
            {
                string ip = string(pReqUserLoginField->BrokerID);
                string udp_port = "";
                if (ip.substr(0, 6) == "udp://")
                {
                    ip = ip.substr(6);
                }
                auto pos = ip.find(':');
                if (pos != string::npos)
                {
                    udp_port = ip.substr(pos + 1);
                }
                ip = ip.substr(0, pos);
                int port = stoi(udp_port);

                REMD_OpenSetting open_setting;
                open_setting.ConnectID = 7070;
                if (exchange_ == "sh")
                {
                    open_setting.SubscribedMarkets = "SH";
                    open_setting.SubscribedDataType = REMD_DATA_TYPE_SNAPSHOT
                        | REMD_DATA_TYPE_ORDER_QUEUE 
                        | REMD_DATA_TYPE_ORDER_DETAIL 
                        | REMD_DATA_TYPE_TRADE_DETAIL;
                }
                else
                {
                    open_setting.SubscribedMarkets = "SZ";
                    open_setting.SubscribedDataType = REMD_DATA_TYPE_SNAPSHOT;
                }
                strcpy(open_setting.MulitcastInterface, pReqUserLoginField->UserID);
                strcpy(open_setting.MulitcastIP, ip.c_str());
                open_setting.MulitcastPort = port;
                strcpy(open_setting.RetransmitAddr, tcp_addr_.c_str());
                open_setting.RetransmitPort = tcp_port_;
                strcpy(open_setting.UserName, pReqUserLoginField->Password);
                strcpy(open_setting.Password, pReqUserLoginField->Password);
                open_setting.SubscribedCodes = "510050.sh;";
                open_setting.DataHandler = DataHandle;
                open_setting.SystemHandler = SystemHandle;
                REMD_ERROR err;
                handle_ = REMD_Open(&open_setting, &err);
                assert(handle_);
                // 调用后台线程的join
                // REMD_Wait(handle_);
                cout << "remd wait" << endl;
                return 0;
            }
        private:
            static _spi_i * spi_;
            string exchange_;
            string tcp_addr_;
            int tcp_port_;
            REMDHandle handle_;
    };

    _spi_i * _api_t::spi_ = nullptr;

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

