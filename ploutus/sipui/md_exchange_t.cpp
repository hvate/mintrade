/*
 * Copyright 2018 YanYun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Ting Lai
 */

#include "md_exchange_t.h"

#include <ploutus/exchange/ftdc/md_exchange_imp_t.h>
#include <ploutus/log/logger_t.h>

#include <boost/property_tree/ptree.hpp>
#include <boost/property_tree/ini_parser.hpp>
#include <boost/filesystem.hpp>

#include <thread>
#include <chrono>
#include <string>
#include <iostream>
#include <map>
#include <vector>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <fstream>
#include <algorithm>
#include <sstream>
#include <time.h>
#include <assert.h>

#include <sipui2wap.h>

#include "tshmarket.h"
#include "tszmarket.h"
#include "tshfemarket.h"
#include "tshopmarket.h"
#include "tszopmarket.h"
#include "tinemarket.h"
#include "tdcemarket.h"
#include "tcffexmarket.h"
#include "tczcemarket.h"
#include "thkmarket.h"  
#include "tshhkmarket.h"
#include "tszhkmarket.h"
#include "tzzzsmarket.h"
#include "tnqmarket.h"


using namespace sipui;
using namespace ploutus::exchange::ftdc;
using ploutus::protobuf::msg_t;

namespace sipui_md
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
    
    struct md_data_t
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

using namespace sipui_md;

namespace ploutus
{
    namespace exchange
    {
        namespace ftdc
        {
            template<>
            struct to_core_market_data_t<md_data_t>
            {
                void operator() (market_data_t &to, const md_data_t & from, uint64_t nano_since_epoch)
                {
                    to.set_contract(from.InstrumentID);
                    to.mutable_timestamps()->set_exchange(calendar_time_t(md_traits<md_data_t>::to_date(from), md_traits<md_data_t>::to_time(from)).nano_since_epoch());
                    to.mutable_timestamps()->set_dataserver(nano_since_epoch);
                    to.set_tradingday(md_day_traits<md_data_t>::to_trade_day(from));
                }
            };
            
            template<>
            struct to_market_data_t<md_data_t> : public to_core_market_data_t<md_data_t>
            {
                void operator() (market_data_t &to, const md_data_t & from, uint64_t nano_since_epoch)
                {
                    to.Clear();
                    to_core_market_data_t<md_data_t>::operator()(to, from, nano_since_epoch);
                    auto type = from.DataType;
                    if (type == MDS_L1_SNAPSHOT)
                    {
                        to.set_lastprice(from.SnapShot.LastPrice);
                        to.set_total_volume(from.SnapShot.TotalVolume);
                        to.set_total_turnover(from.SnapShot.TotalTurnover);
                        to.set_volume(from.SnapShot.Volume);
                        to.set_turnover(from.SnapShot.Turnover);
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
                        to.mutable_l2_order()->set_side(std::string(from.L2Order.Side));
                        to.mutable_l2_order()->set_order_type(std::string(from.L2Order.OrderType));
                        to.mutable_l2_order()->set_seq_num(from.L2Order.SeqNum);
                    }
                    else if (type == MDS_L2_TRADE)
                    {
                        to.set_lastprice(from.SnapShot.LastPrice);
                        to.set_volume(-1);
                        to.mutable_l2_trade()->set_trade_price(from.L2Trade.TradePrice);
                        to.mutable_l2_trade()->set_trade_qty(from.L2Trade.TradeQty);
                        to.mutable_l2_trade()->set_trade_money(from.L2Trade.TradeMoney);
                        to.mutable_l2_trade()->set_exec_type(std::string(from.L2Trade.ExecType));
                        to.mutable_l2_trade()->set_seq_num(from.L2Trade.SeqNum);
                        to.mutable_l2_trade()->set_bid_seq_num(from.L2Trade.BidSeqNum);
                        to.mutable_l2_trade()->set_offer_seq_num(from.L2Trade.OfferSeqNum);
                    }
                    else
                    {
                        to.set_lastprice(from.SnapShot.LastPrice);
                        to.set_volume(from.SnapShot.TotalVolume);
                        to.set_turnover(from.SnapShot.TotalTurnover);
                    }
                }
            };
        }
    }
}

namespace
{
    typedef int32_t int32;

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
    
    std::string to_upper(const std::string &s)
    {
        std::string sString = s;
        for (auto iter = sString.begin(); iter != sString.end(); ++iter)
        {
            *iter = toupper(*iter);
        }
        return sString;
    }

    std::vector<std::string> sepstr(const std::string &sStr, const std::string& sSep, bool withEmpty = false)
    {
        std::vector<std::string> vt;
        std::string::size_type pos = 0;
        std::string::size_type pos1 = 0;
        while (true)
        {
            std::string s;
            pos1 = sStr.find_first_of(sSep, pos);
            if (pos1 == std::string::npos)
            {
                if (pos + 1 <= sStr.length())
                {
                    s = sStr.substr(pos);
                }
            }
            else if (pos1 == pos)
            {
                s = "";
            }
            else
            {
                s = sStr.substr(pos, pos1 - pos);
                pos = pos1;
            }
            if (withEmpty)
            {
                vt.push_back(s);
            }
            else
            {
                if (!s.empty())
                {
                    vt.push_back(s);
                }
            }
            if (pos1 == std::string::npos)
            {
                break;
            }
            pos++;
        }
        return vt;
    }

    std::string tstoHex(const char* s, const int iLen, int iSplit = 16)
    {
        std::string ret;
        int iCount = 0;
        char tmp[4] = { 0 };
        while (iCount < iLen)
        {
            snprintf(tmp, sizeof(tmp), "%02x", *s++);
            ret += std::string(tmp);
            ++iCount;
            if (iCount > 0 && iCount % iSplit == 0) ret += "\n";
            else ret += " ";
        }
        return ret;
    }

    std::string safecode(const std::string& code)
    {
        std::vector<std::string> vtmp = sepstr(code, ".");
        if (vtmp.size() != 3) 
        {
            return code;
        }
        std::string ret = to_upper(vtmp[0]) + "." + vtmp[1] + "." + to_upper(vtmp[2]);
        return ret;
    }

    const char* GetErrDes(T_I32 icode) 
    {
        static const char* pnull = "NULL";
        static const struct MSGCODE 
        {
            T_I32		icode;	///< ´íÎóÂë
            const char* sdes;	///< ´íÎóÃèÊö
        }errcode[] =
        {
            //¹«ÓÃ
            { SIPE_OK, "OK" },
            { SIPE_ERR, "ERROR" },
            { SIPE_ERRHANDLE, "INVALID_SIPHANDLE" },
     
            //TCPÍ¨Ñ¶²ã
            { SIPE_TCPCONNECTERR, "SIPE_TCPCONNECTERR" },
            { SIPE_PROXY_CONNECTERR, "SIPE_PROXY_CONNECTERR" },
            { SIPE_PROXY_AUTHERR, "SIPE_PROXY_AUTHERR" },
            { SIPE_DISCONNECT, "SIPE_DISCONNECT" },
            { SIPE_TCPIOERR, "SIPE_TCPIOERR" },
     
            //TCPÏûÏ¢²ã
            { SIPE_TCPMSGERR, "SIPE_TCPMSGERR" },
            { SIPE_TIMEOUT, "SIPE_TIMEOUT" },
     
            //ÏûÏ¢´«Êä²ã´íÎó
            { SIPE_PKGFMT, "SIPE_PKGFMT" },
     
            //Ð­Òé²ã
            { SIPE_PKGCODE, "SIPE_PKGCODE" },
            { SIPE_PKGDATA, "SIPE_PKGDATA" },
            { SIPE_ASYNCONNECTOK, "SIPE_ASYNCONNECTOK" },
            { SIPE_ASYNCONNECTERR, "SIPE_ASYNCONNECTERR" },
     
            //Ó¦ÓÃ²ã
            { SIPE_VERSION, "SIPE_VERSION" },
            { SIPE_NOUSER, "SIPE_NOUSER" },
            { SIPE_USERAUTH, "SIPE_USERAUTH" },
            { SIPE_NOPOWER, "SIPE_NOPOWER" },
            { SIPE_NOTAG, "SIPE_NOTAG" },
            { SIPE_NODATA, "SIPE_NODATA" },
            { SIPE_MSGTYPE, "SIPE_MSGTYPE" },
            { SIPE_MSGSIZE, "SIPE_MSGSIZE" },
     
            { SIPE_DATALINE, "SIPE_DATALINE" },
            { SIPE_DSLCONFULL, "SIPE_DSLCONFULL" },
     
            { SIPE_TAGMSGSEQNO, "SIPE_TAGMSGSEQNO" },
     
            { SIPE_IPERR, "SIPE_IPERR" },
            { SIPE_MACERR, "SIPE_MACERR" },
     
            { SIPE_CONNECTFULL, "SIPE_CONNECTFULL" },
            { SIPE_SSCFULL, "SIPE_SSCFULL" },
            { SIPE_USERLOCKED,"SIPE_USERLOCKED" },
            { SIPE_USEREXDATE ,"SIPE_USEREXDATE"},
     
            { SIPE_ERRARGS, "SIPE_ERRARGS" },
            { SIPE_DSLMAINEXIST, "SISIPE_DSLMAINEXIST" },
            { SIPE_SVRMEMERR, "SIPE_SVRMEMERR" },
     
           // { SIPE_USEREXDATE ,"SIPE_USEREXDATE"},
     
            { SIPE_SVREXIST, "SIPE_SVREXIST" },
     
            { SIPE_TDAUSERERR, "SIPE_TDAUSERERR" },
            { SIPE_TAGNOTSUBSCRIPT, "SIPE_TAGNOTSUBSCRIPT" },
            { SIPE_TDAUSERFULL, "SIPE_TDAUSERFULL" },
            { SIPE_TDANOUSERID, "SIPE_TDANOUSERID" }
        };

        T_U32 i, un = sizeof(errcode) / sizeof(MSGCODE);
        for (i = 0; i < un; i++)
        {
            if (errcode[i].icode == icode)
            {
                return errcode[i].sdes;
            }
        }
        return pnull;
    }

    class _api_t;

    class _spi_i
    {
        public:
            _spi_i()
            {
            }
            virtual void OnFrontConnected() = 0;
            virtual void OnRspUserLogin(loginrsp_field_t *pRspUserLogin, rsp_info_t *pRspInfo, int nRequestID, bool bIsLast) = 0;
            virtual void OnRspSubMarketData(instr_field_t *pSpecificInstrument, rsp_info_t *pRspInfo, int nRequestID, bool bIsLast) = 0;
            virtual void OnRtnDepthMarketData(md_data_t *pDepthMarketData) = 0;
            virtual ~_spi_i()
            {
            }

            void enqueue_subscribe_rsp(instr_field_t instr)
            {
                {
                    std::unique_lock<std::mutex> lock(mutex_);
                    if (instr2total_volume_.find(std::string(instr.InstrumentID)+".10") != instr2total_volume_.end()
                        || instr2total_value_.find(std::string(instr.InstrumentID)+".10") != instr2total_value_.end()
                        || instr2total_volume_.find(std::string(instr.InstrumentID)+".20") != instr2total_volume_.end()
                        || instr2total_value_.find(std::string(instr.InstrumentID)+".20") != instr2total_value_.end())
                    {
                        return;
                    }
                    instr2total_volume_[std::string(instr.InstrumentID)+".10"] = 0;
                    instr2total_value_[std::string(instr.InstrumentID)+".10"] = 0;
                    instr2total_volume_[std::string(instr.InstrumentID)+".20"] = 0;
                    instr2total_value_[std::string(instr.InstrumentID)+".20"] = 0;
                }
                cv_.notify_one();
            }

            bool volume_process(const std::string & instr, int64_t total_volume, int64_t & volume)
            {
                std::unique_lock<std::mutex> lock(mutex_);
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

            bool value_process(const std::string & instr, int64_t total_value, int64_t & value)
            {
                std::unique_lock<std::mutex> lock(mutex_);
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

            void remove_subscribe_instr(const std::string & instr)
            {
                std::unique_lock<std::mutex> lock(mutex_);
                instr2total_volume_.erase(instr+".10");
                instr2total_value_.erase(instr+".10");
                instr2total_volume_.erase(instr+".20");
                instr2total_value_.erase(instr+".20");
            }

        private:
            friend class _api_t;
            int32 ProcessIndexData(const T_SIPTAGMSG* ptag);
            int32 ProcessL1SHMarketData(const T_SIPTAGMSG* ptag);
            int32 ProcessL1SZMarketData(const T_SIPTAGMSG* ptag);
            int32 ProcessL2SHMarketData(const T_SIPTAGMSG* ptag);
            int32 ProcessL2SZMarketData(const T_SIPTAGMSG* ptag);
            int32 ProcessL2BestOrderMarketData(const T_SIPTAGMSG* ptag);
            int32 ProcessL2OrderMarketData(const T_SIPTAGMSG* ptag);
            int32 ProcessL2SHTradeMarketData(const T_SIPTAGMSG* ptag);
            int32 ProcessL2SZTradeMarketData(const T_SIPTAGMSG* ptag);
            void DoMsg(T_SIPTAGMSG* ptag);
            void OnNotifyMsg(TPKG_SIP* pPkg);

            std::string code_md2local(std::string sCode) 
            {
                auto vec = sepstr(sCode, ".");
                assert(vec.size() == 3);
                std::string instr("");
                if (vec[2] == "ZK") 
                {
                    instr += "i";
                }
                instr += vec[1] + "." + vec[0];
                return instr;
            }

            template<typename T>
            std::string arrToStr(T * p, size_t iCount, std::string link = ",")
            {
                std::ostringstream oss;
                oss << "[";
                for (size_t i = 0; i < iCount; i++)
                {
                    oss << p[i];
                    if (i != iCount - 1)
                    {
                        oss << ", ";
                    }
                }
                oss << "]";
                return oss.str();
            }

        private:
            std::mutex mutex_;
            std::condition_variable cv_;
            std::map<std::string, int64_t> instr2total_volume_;
            std::map<std::string, int64_t> instr2total_value_;
            /*
        private:
            */
    }; // end class _spi_i

    int32 _spi_i::ProcessL1SHMarketData(const T_SIPTAGMSG* ptag)
    {
        char *pDataContent = (char*)ptag->MsgData;
        PSH_StockMarketDataL1 d = reinterpret_cast<PSH_StockMarketDataL1>(pDataContent);
        std::string sCode = std::string(ptag->Code);
        std::string instr = code_md2local(sCode);
        logger_t::verbose(
            "sh L1 time: {}\n" 
            "inst: {}\n"
            "status: {}\n" 
            "preclose: {}\n" 
            "o: {}\n" 
            "h: {}\n" 
            "l: {}\n" 
            "match: {}\n" 
            "ask price: {}\n" 
            "ask vol: {}\n" 
            "bid price: {}\n" 
            "bid vol: {}\n" 
            "bishu: {}\n" 
            "volume: {}\n" 
            "turnover: {}\n" 
            "h limit: {}\n" 
            "l limit: {}\n" 
            "tradeingpphasecode: {}\n",
            d->nTime,
            instr,
            d->nStatus,
            d->uPreClose,
            d->uOpen,
            d->uHigh,
            d->uLow,
            d->uMatch,
            arrToStr<T_U32>(d->uAskPrice, sizeof(d->uAskPrice) / sizeof(T_U32)),
            arrToStr<T_U32>(d->uAskVol, sizeof(d->uAskVol) / sizeof(T_U32)),
            arrToStr<T_U32>(d->uBidPrice, sizeof(d->uBidPrice) / sizeof(T_U32)),
            arrToStr<T_U32>(d->uBidVol, sizeof(d->uBidVol) / sizeof(T_U32)),
            d->uNumTrades,
            d->iVolume,
            d->iTurnover,
            d->uHighLimited,
            d->uLowLimited,
            d->sTradingPhaseCode
        );
        int64_t total_volume = d->iVolume;
        int64_t volume = 0;
        int64_t total_value = d->iTurnover;
        int64_t turnover = 0;
        double RATIO = 10000.0;
        md_data_t md;
        md.DataType = MDS_L1_SNAPSHOT;
        strcpy(md.InstrumentID, instr.c_str());
        md.SnapShot.LastPrice = d->uMatch / RATIO;
        md.SnapShot.TotalVolume = total_volume;
        md.SnapShot.TotalTurnover = total_value;
        std::string sub_instr = instr + ".10";

        if (volume_process(sub_instr, total_volume, volume)) 
        {
            md.SnapShot.Volume = volume;
        }

        if (value_process(sub_instr, total_value, turnover)) 
        {
            md.SnapShot.Turnover = turnover;
        }

        for (int i = 0; i <= 4; ++i)
        {
            md.SnapShot.BidPrice[i] = d->uBidPrice[i] / RATIO;
            md.SnapShot.BidOrderQty[i] = d->uBidVol[i];
            md.SnapShot.OfferPrice[i] = d->uAskPrice[i] / RATIO;
            md.SnapShot.OfferOrderQty[i] = d->uAskVol[i];
        }

        auto day = d->nActionDay;
        assert(day < 99999999);
        sprintf(md.TradingDay, "%d", day);
        sprintf(md.ActionDay, "%d", day);
        auto time = d->nTime;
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
                "ask price: {},\n" 
                "ask vol: {},\n" 
                "bid price: {},\n" 
                "bid vol: {},\n"
                "day: {},\n"
                "time: {},\n"
                "mili: {}\n",
                md.InstrumentID,
                md.SnapShot.LastPrice,
                md.SnapShot.TotalVolume,
                md.SnapShot.TotalTurnover,
                md.SnapShot.Volume,
                md.SnapShot.Turnover,
                arrToStr<double>(md.SnapShot.OfferPrice, sizeof(md.SnapShot.OfferPrice)/sizeof(double)),
                arrToStr<int64_t>(md.SnapShot.OfferOrderQty, sizeof(md.SnapShot.OfferOrderQty)/sizeof(int64_t)),
                arrToStr<double>(md.SnapShot.BidPrice, sizeof(md.SnapShot.BidPrice)/sizeof(double)),
                arrToStr<int64_t>(md.SnapShot.BidOrderQty, sizeof(md.SnapShot.BidOrderQty)/sizeof(int64_t)),
                md.TradingDay,
                md.UpdateTime,
                md.UpdateMillisec);
        return 0;
    }

    int32 _spi_i::ProcessL1SZMarketData(const T_SIPTAGMSG* ptag)
    {
        char *pDataContent = (char*)ptag->MsgData;
        PSZ_StockMarketDataL1 d = reinterpret_cast<PSZ_StockMarketDataL1>(pDataContent);
        std::string sCode = std::string(ptag->Code);
        std::string instr = code_md2local(sCode);
        logger_t::verbose(
            "sz L1 time: {}\n" 
            "inst: {}\n"
            "status: {}\n" 
            "preclose: {}\n" 
            "o: {}\n" 
            "h: {}\n" 
            "l: {}\n" 
            "match: {}\n" 
            "ask price: {}\n" 
            "ask vol: {}\n" 
            "bid price: {}\n" 
            "bid vol: {}\n" 
            "bishu: {}\n" 
            "volume: {}\n" 
            "turnover: {}\n" 
            "h limit: {}\n" 
            "l limit: {}\n" 
            "tradeingpphasecode: {}\n",
            d->nTime,
            instr,
            d->nStatus,
            d->uPreClose,
            d->uOpen,
            d->uHigh,
            d->uLow,
            d->uMatch,
            arrToStr<T_U32>(d->uAskPrice, sizeof(d->uAskPrice) / sizeof(T_U32)),
            arrToStr<T_U32>(d->uAskVol, sizeof(d->uAskVol) / sizeof(T_U32)),
            arrToStr<T_U32>(d->uBidPrice, sizeof(d->uBidPrice) / sizeof(T_U32)),
            arrToStr<T_U32>(d->uBidVol, sizeof(d->uBidVol) / sizeof(T_U32)),
            d->uNumTrades,
            d->iVolume,
            d->iTurnover,
            d->uHighLimited,
            d->uLowLimited,
            d->sTradingPhraseCode
        );

        int64_t total_volume = d->iVolume;
        int64_t volume = 0;
        int64_t total_value = d->iTurnover;
        int64_t turnover = 0;
        double RATIO = 10000.0;

        md_data_t md;
        md.DataType = MDS_L1_SNAPSHOT;
        strcpy(md.InstrumentID, instr.c_str());
        md.SnapShot.LastPrice = d->uMatch / RATIO;
        md.SnapShot.TotalVolume = total_volume;
        md.SnapShot.TotalTurnover = total_value;
        std::string sub_instr = instr + ".10";
        if (volume_process(sub_instr, total_volume, volume)) 
        {
            md.SnapShot.Volume = volume;
        }

        if (value_process(sub_instr, total_value, turnover)) 
        {
            md.SnapShot.Turnover = turnover;
        }

        for (int i = 0; i <= 4; ++i)
        {
            md.SnapShot.BidPrice[i] = d->uBidPrice[i] / RATIO;
            md.SnapShot.BidOrderQty[i] = d->uBidVol[i];
            md.SnapShot.OfferPrice[i] = d->uAskPrice[i] / RATIO;
            md.SnapShot.OfferOrderQty[i] = d->uAskVol[i];
        }

        auto day = d->nActionDay;
        assert(day < 99999999);
        sprintf(md.TradingDay, "%d", day);
        sprintf(md.ActionDay, "%d", day);
        auto time = d->nTime;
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
                "ask price: {},\n" 
                "ask vol: {},\n" 
                "bid price: {},\n" 
                "bid vol: {},\n"
                "day: {},\n"
                "time: {},\n"
                "mili: {}\n",
                md.InstrumentID,
                md.SnapShot.LastPrice,
                md.SnapShot.TotalVolume,
                md.SnapShot.TotalTurnover,
                md.SnapShot.Volume,
                md.SnapShot.Turnover,
                arrToStr<double>(md.SnapShot.OfferPrice, sizeof(md.SnapShot.OfferPrice)/sizeof(double)),
                arrToStr<int64_t>(md.SnapShot.OfferOrderQty, sizeof(md.SnapShot.OfferOrderQty)/sizeof(int64_t)),
                arrToStr<double>(md.SnapShot.BidPrice, sizeof(md.SnapShot.BidPrice)/sizeof(double)),
                arrToStr<int64_t>(md.SnapShot.BidOrderQty, sizeof(md.SnapShot.BidOrderQty)/sizeof(int64_t)),
                md.TradingDay,
                md.UpdateTime,
                md.UpdateMillisec);
        return 0;
    }

    int32 _spi_i::ProcessIndexData(const T_SIPTAGMSG* ptag)
    {
        char *pDataContent = (char*)ptag->MsgData;
        PSH_StockIndex data = reinterpret_cast<PSH_StockIndex>(pDataContent);
        std::string sCode = std::string(ptag->Code);
        std::string instr = code_md2local(sCode);
        logger_t::verbose(
            "index data,time: {}\n"
            "open: {}\n"
            "low: {}\n"
            "high: {}\n"
            "now: {}\n"
            "volume: {}\n"
            "turnover: {}\n",
            data->nTime,
            data->nOpenIndex,
            data->nLowIndex,
            data->nHighIndex, 
            data->nLastIndex,
            data->iTotalVolume, 
            data->iTurnover
        );

        int64_t total_volume = data->iTotalVolume;
        int64_t volume = 0;
        int64_t total_value = data->iTurnover;
        int64_t turnover = 0;
        double RATIO = 10000.0;

        md_data_t md;
        strcpy(md.InstrumentID, instr.c_str());
        md.SnapShot.LastPrice = data->nLastIndex / RATIO;
        md.SnapShot.TotalVolume = total_volume;
        md.SnapShot.TotalTurnover = data->iTurnover;
        auto day = data->nActionDay;
        assert(day < 99999999);
        sprintf(md.TradingDay, "%d", day);
        sprintf(md.ActionDay, "%d", day);
        auto time = data->nTime;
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
        return 0;
    }

    int32 _spi_i::ProcessL2SHMarketData(const T_SIPTAGMSG* ptag)
    {
        char *pDataContent = (char*)ptag->MsgData;
        PSH_StockMarketDataL2 data = reinterpret_cast<PSH_StockMarketDataL2>(pDataContent);
        std::string sCode = std::string(ptag->Code);
        std::string instr = code_md2local(sCode);
        logger_t::verbose(
            "L2 data, time{}\n"
            ",instr {}\n"
            ",seq{}\n"
            ",filler{}\n"
            ",len{}\n"
            ",status{}\n"
            ",preclose{}\n"
            ",open{}\n"
            ",high{}\n"
            ",low{}\n"
            ",match{}\n"
            ",ask price: {}\n" 
            ",ask vol: {}\n" 
            ",bid price: {}\n" 
            ",bid vol: {}\n" 
            ",tradenum{}\n"
            ",volume{}\n"
            ",money{}\n"
            ",sTradingPhraseCode{}\n",
            data->nTime,
            instr,
            ptag->SeqNum,
            ptag->Filler,
            ptag->MsgDataSize,
            data->nStatus,
            data->uPreClose,
            data->uOpen,
            data->uHigh,
            data->uLow,
            data->uMatch,
            arrToStr<T_U32>(data->uAskPrice, sizeof(data->uAskPrice) / sizeof(T_U32)),
            arrToStr<T_U32>(data->uAskVol, sizeof(data->uAskVol) / sizeof(T_U32)),
            arrToStr<T_U32>(data->uBidPrice, sizeof(data->uBidPrice) / sizeof(T_U32)),
            arrToStr<T_U32>(data->uBidVol, sizeof(data->uBidVol) / sizeof(T_U32)),
            data->uNumTrades,
            data->iVolume,
            data->iTurnover,
            data->sTradingPhraseCode
        );

        int64_t total_volume = data->iVolume;
        int64_t volume = 0;
        int64_t total_value = data->iTurnover;
        int64_t turnover = 0;
        double RATIO = 10000.0;
        md_data_t md;
        md.DataType = MDS_L2_SNAPSHOT;
        strcpy(md.InstrumentID, instr.c_str());
        md.SnapShot.LastPrice = data->uMatch / RATIO;
        md.SnapShot.TotalVolume = total_volume;
        md.SnapShot.TotalTurnover = total_value;
        std::string sub_instr = instr + ".20";

        if (volume_process(sub_instr, total_volume, volume)) 
        {
            md.SnapShot.Volume = volume;
        }

        if (value_process(sub_instr, total_value, turnover)) 
        {
            md.SnapShot.Turnover = turnover;
        }
        
        md.L2SnapShot.TotalBidQty = data->iTotalBidVol;
        md.L2SnapShot.TotalOfferQty = data->iTotalAskVol;
        md.L2SnapShot.WeightedAvgBidPrice = data->uWeightedAvgBidPrice;
        md.L2SnapShot.WeightedAvgOfferPrice = data->uWeightedAvgBidPrice;
        for (int i = 0; i < 10; ++i)
        {
            md.SnapShot.BidPrice[i] = data->uBidPrice[i] / RATIO;
            md.SnapShot.BidOrderQty[i] = data->uBidVol[i];
            md.SnapShot.OfferPrice[i] = data->uAskPrice[i] / RATIO;
            md.SnapShot.OfferOrderQty[i] = data->uAskVol[i];
        }
        auto day = data->nActionDay;
        assert(day < 99999999);
        sprintf(md.TradingDay, "%d", day);
        sprintf(md.ActionDay, "%d", day);
        auto time = data->nTime;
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
                "ask price: {},\n" 
                "ask vol: {},\n" 
                "bid price: {},\n" 
                "bid vol: {},\n"
                "day: {},\n"
                "time: {},\n"
                "mili: {}\n",
                md.InstrumentID,
                md.SnapShot.LastPrice,
                md.SnapShot.TotalVolume,
                md.SnapShot.TotalTurnover,
                md.SnapShot.Volume,
                md.SnapShot.Turnover,
                arrToStr<double>(md.SnapShot.OfferPrice, sizeof(md.SnapShot.OfferPrice)/sizeof(double)),
                arrToStr<int64_t>(md.SnapShot.OfferOrderQty, sizeof(md.SnapShot.OfferOrderQty)/sizeof(int64_t)),
                arrToStr<double>(md.SnapShot.BidPrice, sizeof(md.SnapShot.BidPrice)/sizeof(double)),
                arrToStr<int64_t>(md.SnapShot.BidOrderQty, sizeof(md.SnapShot.BidOrderQty)/sizeof(int64_t)),
                md.TradingDay,
                md.UpdateTime,
                md.UpdateMillisec);
        return 0;
    }

    int32 _spi_i::ProcessL2SZMarketData(const T_SIPTAGMSG* ptag)
    {
        char *pDataContent = (char*)ptag->MsgData;
        PSZ_StockMarketDataL2 data = reinterpret_cast<PSZ_StockMarketDataL2>(pDataContent);
        std::string sCode = std::string(ptag->Code);
        std::string instr = code_md2local(sCode);
        logger_t::verbose(
            "L2 data, time{}\n"
            ",instr {}\n"
            ",seq{}\n"
            ",filler{}\n"
            ",len{}\n"
            ",status{}\n"
            ",preclose{}\n"
            ",open{}\n"
            ",high{}\n"
            ",low{}\n"
            ",match{}\n"
            ",ask price: {}\n" 
            ",ask vol: {}\n" 
            ",bid price: {}\n" 
            ",bid vol: {}\n" 
            ",tradenum{}\n"
            ",volume{}\n"
            ",money{}\n"
            ",sTradingPhraseCode{}\n",
            data->nTime,
            instr,
            ptag->SeqNum,
            ptag->Filler,
            ptag->MsgDataSize,
            data->nStatus,
            data->uPreClose,
            data->uOpen,
            data->uHigh,
            data->uLow,
            data->uMatch,
            arrToStr<T_U32>(data->uAskPrice, sizeof(data->uAskPrice) / sizeof(T_U32)),
            arrToStr<T_U32>(data->uAskVol, sizeof(data->uAskVol) / sizeof(T_U32)),
            arrToStr<T_U32>(data->uBidPrice, sizeof(data->uBidPrice) / sizeof(T_U32)),
            arrToStr<T_U32>(data->uBidVol, sizeof(data->uBidVol) / sizeof(T_U32)),
            data->uNumTrades,
            data->iVolume,
            data->iTurnover,
            data->sTradingPhraseCode
        );

        int64_t total_volume = data->iVolume;
        int64_t volume = 0;
        int64_t total_value = data->iTurnover;
        int64_t turnover = 0;
        double RATIO = 10000.0;

        md_data_t md;
        md.DataType = MDS_L2_SNAPSHOT;
        strcpy(md.InstrumentID, instr.c_str());
        md.SnapShot.LastPrice = data->uMatch / RATIO;
        md.SnapShot.TotalVolume = total_volume;
        md.SnapShot.TotalTurnover = total_value;
        std::string sub_instr = instr + ".20";
        if (volume_process(sub_instr, total_volume, volume)) 
        {
            md.SnapShot.Volume = volume;
        }

        if (value_process(sub_instr, total_value, turnover)) 
        {
            md.SnapShot.Turnover = turnover;
        }
        
        md.L2SnapShot.TotalBidQty = data->iTotalBidVol;
        md.L2SnapShot.TotalOfferQty = data->iTotalAskVol;
        md.L2SnapShot.WeightedAvgBidPrice = data->uWeightedAvgBidPrice;
        md.L2SnapShot.WeightedAvgOfferPrice = data->uWeightedAvgBidPrice;

        for (int i = 0; i < 10; ++i)
        {
            md.SnapShot.BidPrice[i] = data->uBidPrice[i] / RATIO;
            md.SnapShot.BidOrderQty[i] = data->uBidVol[i];
            md.SnapShot.OfferPrice[i] = data->uAskPrice[i] / RATIO;
            md.SnapShot.OfferOrderQty[i] = data->uAskVol[i];
        }

        auto day = data->nActionDay;
        assert(day < 99999999);
        sprintf(md.TradingDay, "%d", day);
        sprintf(md.ActionDay, "%d", day);
        auto time = data->nTime;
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
                "ask price: {},\n" 
                "ask vol: {},\n" 
                "bid price: {},\n" 
                "bid vol: {},\n"
                "day: {},\n"
                "time: {},\n"
                "mili: {}\n",
                md.InstrumentID,
                md.SnapShot.LastPrice,
                md.SnapShot.TotalVolume,
                md.SnapShot.TotalTurnover,
                md.SnapShot.Volume,
                md.SnapShot.Turnover,
                arrToStr<double>(md.SnapShot.OfferPrice, sizeof(md.SnapShot.OfferPrice)/sizeof(double)),
                arrToStr<int64_t>(md.SnapShot.OfferOrderQty, sizeof(md.SnapShot.OfferOrderQty)/sizeof(int64_t)),
                arrToStr<double>(md.SnapShot.BidPrice, sizeof(md.SnapShot.BidPrice)/sizeof(double)),
                arrToStr<int64_t>(md.SnapShot.BidOrderQty, sizeof(md.SnapShot.BidOrderQty)/sizeof(int64_t)),
                md.TradingDay,
                md.UpdateTime,
                md.UpdateMillisec);
        return 0;
    }

    int32 _spi_i::ProcessL2BestOrderMarketData(const T_SIPTAGMSG* ptag)
    {
        char *pDataContent = (char*)ptag->MsgData;
        PSZ_StockStepOrder data = reinterpret_cast<PSZ_StockStepOrder>(pDataContent);
        std::string sCode = std::string(ptag->Code);
        std::string instr = code_md2local(sCode);

        int iCount = (reinterpret_cast<POrderQueueHead>(pDataContent))->nItem;
        std::string sMarket = (ptag->MsgType == 1002) ? "SH" : "SZ";
        logger_t::verbose("{} WD", sMarket);

        for (int i = 0; i < iCount; i++)
        {
            char* pData = pDataContent + sizeof(Stock_OrderQueue_Head) + i * sizeof(Stock_OrderQueue);
            POrderQueueItem data = reinterpret_cast<POrderQueueItem>(pData);

            int sum = 0;
            for (int k = 0; k < data->nABItems; k++)
            {
                sum += data->nABVolume[k];
            }
            std::cout << "<" << i << ">" << "time:" << data->nTime << " " << (data->nSide == 66 ? "bid" : "sell") << std::endl
                << " p:" << data->nPrice << ",orders:" << data->nOrders << ",ABItem:" << data->nABItems
                << std::endl;
        }
        return 0;
    }

    int32 _spi_i::ProcessL2OrderMarketData(const T_SIPTAGMSG* ptag)
    {
        char *pDataContent = (char*)ptag->MsgData;
        PSZ_StockStepOrder data = reinterpret_cast<PSZ_StockStepOrder>(pDataContent);
        std::string sCode = std::string(ptag->Code);
        std::string instr = code_md2local(sCode);
        logger_t::verbose("sz zw, time {}\n ,side {}\n ,seq {}\n ,price {}\n ,count {}\n", data->i64TransactTime, data->cSide, data->i64ApplSeqNum, data->i64Price, data->i64OrderQty);

        md_data_t md;
        md.DataType = MDS_L2_ORDER;
        strcpy(md.InstrumentID, instr.c_str());
        
        char side = data->cSide;
        strcpy(md.L2Order.Side, &side);
        md.L2Order.SeqNum = data->i64ApplSeqNum;

        double RATIO = 10000.0;
        md.L2Order.Price = data->i64Price / RATIO;
        md.L2Order.OrderQty = data->i64OrderQty;
        auto day = data->nActionDay;
        assert(day < 99999999);
        sprintf(md.TradingDay, "%d", day);
        sprintf(md.ActionDay, "%d", day);
        auto time = data->i64TransactTime;
        auto hour = time / 10000000;
        time = time % 10000000;
        auto min = time / 100000;
        time = time % 100000;
        auto sec = time / 1000;
        sprintf(md.UpdateTime, "%02lld:%02lld:%02lld", hour, min, sec);
        md.UpdateMillisec = time % 1000;
        OnRtnDepthMarketData(&md);
        logger_t::verbose("inst: {},\n day: {},\n time: {},\n mili: {}\n", md.InstrumentID, md.TradingDay, md.UpdateTime, md.UpdateMillisec);

        return 0;
    }

    int32 _spi_i::ProcessL2SZTradeMarketData(const T_SIPTAGMSG* ptag)
    {
        char *pDataContent = (char*)ptag->MsgData;
        PSZ_StockStepTrade data = reinterpret_cast<PSZ_StockStepTrade>(pDataContent);
        std::string sCode = std::string(ptag->Code);
        std::string instr = code_md2local(sCode);
        logger_t::verbose(
                "sz zc ,"
                ",time{}\n"
                ",seq{}\n"
                ",price{}\n"
                ",count{}\n"
                ",streamid{}\n"
                "({})\n" 
                ",securityid{}\n"
                "({})\n" 
                ",securityidsource{}\n"
                "({})\n",
                data->i64TransactTime,
                data->i64ApplSeqNum,
                data->i64LastPx,
                data->i64LastQty,
                std::string(data->sMDStreamID, sizeof(data->sMDStreamID)),
                tstoHex(data->sMDStreamID, sizeof(data->sMDStreamID)),
                data->sSecurityID,
                tstoHex(data->sSecurityID, sizeof(data->sSecurityID)),
                data->sSecurityIDSource,
                tstoHex(data->sSecurityIDSource, sizeof(data->sSecurityIDSource))
        );

        md_data_t md;
        md.DataType = MDS_L2_TRADE;
        strcpy(md.InstrumentID, instr.c_str());
        assert(instr.size() < sizeof(md.InstrumentID));
        char execType = data->cExecType;
        strcpy(md.L2Trade.ExecType, &execType);
        double RATIO = 10000.0;
        md.L2Trade.TradePrice = data->i64LastPx / RATIO;
        md.L2Trade.TradeQty = data->i64LastQty;
        md.L2Trade.TradeMoney = data->i64LastPx * data->i64LastQty / RATIO;
        md.L2Trade.SeqNum = data->i64ApplSeqNum;
        md.L2Trade.BidSeqNum = data->i64BidApplSeqNum;
        md.L2Trade.OfferSeqNum = data->i64BidApplSeqNum;
        
        auto day = data->nActionDay;
        assert(day < 99999999);
        sprintf(md.TradingDay, "%d", day);
        sprintf(md.ActionDay, "%d", day);
        auto time = data->i64TransactTime;
        auto hour = time / 10000000;
        time = time % 10000000;
        auto min = time / 100000;
        time = time % 100000;
        auto sec = time / 1000;
        sprintf(md.UpdateTime, "%02lld:%02lld:%02lld", hour, min, sec);
        md.UpdateMillisec = time % 1000;
        OnRtnDepthMarketData(&md);
        logger_t::verbose("inst: {},\n day: {},\n time: {},\n mili: {}\n", md.InstrumentID, md.TradingDay, md.UpdateTime, md.UpdateMillisec);

        return 0;
    }

    int32 _spi_i::ProcessL2SHTradeMarketData(const T_SIPTAGMSG* ptag)
    {
        char *pDataContent = (char*)ptag->MsgData;
        PSH_StockStepTrade data = reinterpret_cast<PSH_StockStepTrade>(pDataContent);
        std::string sCode = std::string(ptag->Code);
        std::string instr = code_md2local(sCode);
        logger_t::verbose(
                "sh zc ,"
                ",time{}\n"
                ",seq{}\n"
                ",price{}\n"
                ",count{}\n"
                ",money{}\n"
                ",channel{}\n"
                ",buyno {}\n"
                ",sell no {}"
                ,
                data->nTradeTime,
                data->nTradeIndex,
                data->nTradePrice,
                data->iTradeQty,
                data->iTradeMoney,
                data->nTradeChannel,
                data->iTradeBuyNo,
                data->iTradeSellNo
        );

        md_data_t md;
        md.DataType = MDS_L2_TRADE;
        strcpy(md.InstrumentID, instr.c_str());
        assert(instr.size() < sizeof(md.InstrumentID));
        char execType = data->cTradeBSflag;
        strcpy(md.L2Trade.ExecType, &execType);
        double RATIO = 10000.0;
        md.L2Trade.TradePrice = data->nTradePrice / RATIO;
        md.L2Trade.TradeQty = data->iTradeQty;
        md.L2Trade.TradeMoney = data->iTradeMoney / RATIO;
        md.L2Trade.SeqNum = data->nTradeIndex;
        md.L2Trade.BidSeqNum = data->iTradeBuyNo;
        md.L2Trade.OfferSeqNum = data->iTradeSellNo;
        auto day = data->nActionDay;
        assert(day < 99999999);
        sprintf(md.TradingDay, "%d", day);
        sprintf(md.ActionDay, "%d", day);
        auto time = data->nTradeTime;
        auto hour = time / 10000000;
        time = time % 10000000;
        auto min = time / 100000;
        time = time % 100000;
        auto sec = time / 1000;
        sprintf(md.UpdateTime, "%02d:%02d:%02d", hour, min, sec);
        md.UpdateMillisec = time % 1000;
        OnRtnDepthMarketData(&md);
        logger_t::verbose("inst: {},\n day: {},\n time: {},\n mili: {}\n", md.InstrumentID, md.TradingDay, md.UpdateTime, md.UpdateMillisec);

        return 0;
    }

    void _spi_i::DoMsg(T_SIPTAGMSG* ptag) 
    {
        long long  nLocalTime = 0;
        if (ptag->MsgType == 995 || ptag->MsgType == 996)
        {
            return;
        }
        else if (ptag->MsgType == 997)
        {
            //std::string sHeartBeat((char*)&ptag->MsgData,ptag->MsgDataSize);
            //logger_t::verbose("[DoMsg] heart beat: {}.", sHeartBeat);
            return;
        }
        std::string sCode = std::string(ptag->Code);
        static int iOrderInc = 1;
        logger_t::verbose("[DoMsg] [{}], id={}, instr={}, len={}, type={}", iOrderInc++, ptag->SeqNum, sCode, ptag->MsgDataSize, ptag->MsgType);
        char *pDataContent = (char*)ptag->MsgData;

        switch (ptag->MsgType)
        {
            case 1000://SH ZK
            {
                ProcessIndexData(ptag);
                break;
            }

            case 1004://SH L2
            {
                ProcessL2SHMarketData(ptag);
                break;
            }

            case 1005://SH L1
            {
                ProcessL1SHMarketData(ptag);
                break;
            }

            case 2000://SZ ZK 
            {
                ProcessIndexData(ptag);
                break;
            }

            case 2004://SZ L2
            {
                ProcessL2SZMarketData(ptag);
                break;
            }

            case 2005://SZ L1
            {
                ProcessL1SZMarketData(ptag);
                break;
            }

            case 2003://SZ ZW
            {
                ProcessL2OrderMarketData(ptag);
                break;
            }

            case 1001://SH ZC
            {
                ProcessL2SHTradeMarketData(ptag);
                break;
            }

            case 2001://SZ ZC
            {
                ProcessL2SZTradeMarketData(ptag);
                break;
            }

            case 1002://SH WD
            case 2002://SZ WD
            {
                ProcessL2BestOrderMarketData(ptag);
                break;
            }

            case 2009://SZ ZS
            {
                PSZ_StockStepData pZSdata = reinterpret_cast<PSZ_StockStepData>(pDataContent);
                if (pZSdata->type == 1)//SZ ZC 2001
                {
                    PSZ_StockStepTrade data = &pZSdata->data.trans;
                    std::cout << "sz zc from zs ,server time:" << nLocalTime << ",time:" << data->i64TransactTime << std::endl
                        << ",seq:" << data->i64ApplSeqNum
                        << ",price:" << data->i64LastPx << ",count:" << data->i64LastQty << std::endl
                        << ",streamid:" << std::string(data->sMDStreamID, sizeof(data->sMDStreamID)) << "(" << tstoHex(data->sMDStreamID, sizeof(data->sMDStreamID)) << ")" << std::endl
                        << ",securityid:" << data->sSecurityID << "(" << tstoHex(data->sSecurityID, sizeof(data->sSecurityID)) << ")" << std::endl
                        << ",securityidsource:" << data->sSecurityIDSource << "(" << tstoHex(data->sSecurityIDSource, sizeof(data->sSecurityIDSource)) << ")" << std::endl
                        << std::endl;
                }
                else if (pZSdata->type == 2)//SZ ZW 2003
                {
                    PSZ_StockStepOrder data = &pZSdata->data.order;
                    std::cout << "sz zw from zs,server time:" << nLocalTime << ",time:" << data->i64TransactTime << std::endl
                        << ",seq:" << data->i64ApplSeqNum << ",price:" << data->i64Price << ",count:" << data->i64OrderQty << std::endl;
                }
                else
                {
                    std::cout << "unknown type = " << pZSdata->type << " in 2009(sz zs)" << std::endl;
                }
                break;
            }

            case 1010://SH ATP L2
            case 1013://SH ATP L1
            {
                PSH_ATPMarketData d = reinterpret_cast<PSH_ATPMarketData>(pDataContent);
         
                std::cout << "sh ATP " << (ptag->MsgType == 1010 ? "L2" : "L1") << " time:" << d->nTime << std::endl
                    << ",local:" << nLocalTime << ",seq:" << ptag->SeqNum << ",filler:" << ptag->Filler << std::endl
                    << ",len:" << ptag->MsgDataSize << ",status:" << d->nStatus
                    << ",close:" << d->uClosePx << ",trade_num:" << d->uNumTrades << std::endl
                    << ",volume:" << d->iVolume << ",turnover:" << d->iTurnover
                    << ",weituo bid vol:" << d->iTotalBidVol << ",ask vol:" << d->iTotalAskVol << std::endl
                    << ",ask vol:" << arrToStr<T_U32>(d->uAskVol, sizeof(d->uAskVol) / sizeof(T_U32)) << std::endl
                    << ",bid vol:" << arrToStr<T_U32>(d->uBidVol, sizeof(d->uBidVol) / sizeof(T_U32))
                    << std::endl;
                break;
            }

            case 1011://SH ATP ZC
            {
                PSH_ATPStepTrade d = reinterpret_cast<PSH_ATPStepTrade>(pDataContent);
                std::cout << "sh atp zc,time:" << d->nTradeTime << std::endl
                    << ",local:" << nLocalTime << ",seq:" << ptag->SeqNum << ",filler:" << ptag->Filler << std::endl
                    << ",len:" << ptag->MsgDataSize << "|index:" << d->nTradeIndex
                    << ",channel:" << d->nTradeChannel << std::endl
                    << ",[" << d->cTradeBSflag << "]price:" << d->nTradePrice << std::endl
                    << ",count:" << d->iTradeQty << ",money:" << d->iTradeMoney << std::endl
                    << ",buyno:" << d->iTradeBuyNo << ",sell no:" << d->iTradeSellNo << std::endl
                    << std::endl;
                break;
            }

            case 1012://SH ATP WD
            {
                int iCount = (reinterpret_cast<PSH_ATPOrderQueueHead>(pDataContent))->nItem;
                std::string sMarket = "SH";
                std::cout << sMarket << " ATP WD,loca time:" << nLocalTime << std::endl;
                for (int i = 0; i < iCount; i++)
                {
                    char* pData = pDataContent + sizeof(PSH_ATPOrderQueueHead) + i * sizeof(T_SH_ATPOrderQueueItem);
                    PSH_ATPOrderQueueItem data = reinterpret_cast<PSH_ATPOrderQueueItem>(pData);
                    int sum = 0;
                    for (int k = 0; k < data->nABItems; k++)
                    {
                        sum += data->nABVolume[k];
                    }
                    std::cout << "<" << i << ">" << "time:" << data->nTime << " " << (data->nSide == 66 ? "bid" : "sell") << std::endl
                        << " p:" << data->nPrice << ",orders:" << data->nOrders << ",ABItem:" << data->nABItems
                         << std::endl;
                }
                break;
            }

            case 3001://CFE JC
            {
                break;
            }

            case 3002://CFE L1
            {
                PCFFEX_FutursMarketData data = reinterpret_cast<PCFFEX_FutursMarketData>(pDataContent);
                std::cout << "CFE future,time:" << data->nTime << std::endl
                    << ",status:" << data->nStatus
                    << ",preclose:" << data->uPreClose << ",open:" << data->uOpen << std::endl
                    << ",high:" << data->uHigh << ",low:" << data->uLow << ",match:" << data->uMatch << std::endl
                    << ",volume:" << data->iVolume << ",turnover:" << data->iTurnover << std::endl
                    << ",ask price:" << arrToStr<T_U32>(data->uAskPrice, sizeof(data->uAskPrice) / sizeof(T_U32)) << std::endl
                    << ",ask vol:" << arrToStr<T_U32>(data->uAskVol, sizeof(data->uAskVol) / sizeof(T_U32)) << std::endl
                    << ",bid price:" << arrToStr<T_U32>(data->uBidPrice, sizeof(data->uBidPrice) / sizeof(T_U32)) << std::endl
                    << ",bid vol:" << arrToStr<T_U32>(data->uBidVol, sizeof(data->uBidVol) / sizeof(T_U32))
                    << std::endl;
                break;
            }

            case 4001://CZCE JC
            {
                break;
            }

            case 4002://CZCE L1
            {
                PCZCE_FutursMarketData data = reinterpret_cast<PCZCE_FutursMarketData>(pDataContent);
                std::cout << "CFFEX future,time:" << data->nTime << std::endl
                    << ",status:" << data->nStatus
                    << ",preclose:" << data->uPreClose << ",open:" << data->uOpen << std::endl
                    << ",high:" << data->uHigh << ",low:" << data->uLow << ",match:" << data->uMatch << std::endl
                    << ",volume:" << data->iVolume << ",turnover:" << data->iTurnover << std::endl
                    << ",ask price:" << arrToStr<T_U32>(data->uAskPrice, sizeof(data->uAskPrice) / sizeof(T_U32)) << std::endl
                    << ",ask vol:" << arrToStr<T_U32>(data->uAskVol, sizeof(data->uAskVol) / sizeof(T_U32)) << std::endl
                    << ",bid price:" << arrToStr<T_U32>(data->uBidPrice, sizeof(data->uBidPrice) / sizeof(T_U32)) << std::endl
                    << ",bid vol:" << arrToStr<T_U32>(data->uBidVol, sizeof(data->uBidVol) / sizeof(T_U32))
                    << std::endl;
                break;
            }

            case 5001://DCE&&DCEOOP JC
            {
                break;
            }

            case 5002://DCE L1
            {
                PDCE_FutursMarketData data = reinterpret_cast<PDCE_FutursMarketData>(pDataContent);
                 std::cout << "CFE future,time:" << data->nTime << std::endl
                    << ",status:" << data->nStatus
                    << ",preclose:" << data->uPreClose << ",open:" << data->uOpen << std::endl
                    << ",high:" << data->uHigh << ",low:" << data->uLow << ",match:" << data->uMatch << std::endl
                    << ",volume:" << data->iVolume << ",turnover:" << data->iTurnover << std::endl
                    << ",ask price:" << arrToStr<T_U32>(data->uAskPrice, sizeof(data->uAskPrice) / sizeof(T_U32)) << std::endl
                    << ",ask vol:" << arrToStr<T_U32>(data->uAskVol, sizeof(data->uAskVol) / sizeof(T_U32)) << std::endl
                    << ",bid price:" << arrToStr<T_U32>(data->uBidPrice, sizeof(data->uBidPrice) / sizeof(T_U32)) << std::endl
                    << ",bid vol:" << arrToStr<T_U32>(data->uBidVol, sizeof(data->uBidVol) / sizeof(T_U32))
                    << std::endl;
                break;
            }

            case 6001://SHFE JC
            {
                break;
            }

            case 6002://SHFE L1
            {
                PSHFE_FutursMarketData data = reinterpret_cast<PSHFE_FutursMarketData>(pDataContent);
                std::cout << "DCE future,time:" << data->nTime << std::endl
                    << ",status:" << data->nStatus
                    << ",preclose:" << data->uPreClose << ",open:" << data->uOpen
                    << ",high:" << data->uHigh << ",low:" << data->uLow << ",match:" << data->uMatch << std::endl
                    << ",volume:" << data->iVolume << ",turnover:" << data->iTurnover << std::endl
                    << ",ask price:" << arrToStr<T_U32>(data->uAskPrice, sizeof(data->uAskPrice) / sizeof(T_U32)) << std::endl
                    << ",ask vol:" << arrToStr<T_U32>(data->uAskVol,sizeof(data->uAskVol)/sizeof(T_U32)) << std::endl
                    << ",bid price:" << arrToStr<T_U32>(data->uBidPrice,sizeof(data->uBidPrice)/sizeof(T_U32)) << std::endl
                    << ",bid vol:" << arrToStr<T_U32>(data->uBidVol,sizeof(data->uBidVol) / sizeof(T_U32))
                    << std::endl;
                break;
            }

            case 7002://zzzs zk
            {
                PZZZS_IndexMarketData d = reinterpret_cast<PZZZS_IndexMarketData>(pDataContent);
                std::cout << "zzzs zk ,type:" << d->nRecordType << ",time:" << d->nTime << std::endl
                    << "code:" << d->szIndexCode << ",indereferred:" << d->szIndexReferred << ",mk code:" << d->nMarketCode << std::endl
                    << "last:" << d->iRealtimeIndex << ",open:" << d->iOpenValueOfToday << ",max:" << d->iMaximumOfDay << ",min:" << d->iMinimumOfDay << std::endl
                    << "close:" << d->iCloseValueOfToday << ",last close:" << d->iCloseValueOfYesterday << ",rise:" << d->iRiseAndFall << ",(" << float(d->iRiseAndFallRange/(float)100) << "%)"<< std::endl
                    << "volume:" << d->iMatchVolume << ",amount:" << d->iMatchAmount << ",rate:" << d->iExchangeRate << ",money type:" << d->nMoneyType << std::endl
                    << "serial:" << d->nIndexSerial << ",close2:" << d->iCloseValueOfToday2 << ",close3:" << d->iCloseValueOfToday3
                    << std::endl;
                break;
            }

            case 7003://zzzs zj
            {
                PZZZS_EtfIopv d = reinterpret_cast<PZZZS_EtfIopv>(pDataContent);
                std::cout << "zzzs zj,type:" << d->nRecordType << ",time:" << d->nTime << std::endl
                    << ",standby:" << d->szStandby << ",code:" << d->szStockCode << ",name:" << d->szStockName << std::endl
                    << "market:" << d->nMarketCode << ",IOPV:" << d->iIOPV
                    << std::endl;
                    break;
            }

            case 8001://shop jc
            {
                PSHOP_BaseInfo d = reinterpret_cast<PSHOP_BaseInfo>(pDataContent);
                std::cout << "code:" << d->sSecurityID << " " << d->sContractID << ",symbol:" << d->sContractSymbol << std::endl
                    << "type:" << d->sUnderlyingType << ",optiontype:" << d->cOptionType << ",callorput:" << d->cCallOrPut << std::endl
                    << "danwei:" << d->uContractMultiplierUnit << ",exe price:" << d->uExercisePrice << std::endl
                    << "data start:" << d->sStartDate << ",end:" << d->sEndDate << ",exe:" << d->sExerciseDate << ",deliver:" << d->sDeliveryDate << ",expire:" << d->sExpireDate << std::endl
                    << "wei ping cang:" << d->iTotalLongPosition << ",preclose:" << d->uSecurityClosePx << ",settle price:" << d->uSettlPrice << std::endl
                    << ",biaodi preclose:" << d->uUnderlyingClosePx << ",sSecurityStatusFlag:" << d->sSecurityStatusFlag
                    << std::endl;
                break;
            }

            case 8002://shop L1
            {
                PSHOP_MarketData data = reinterpret_cast<PSHOP_MarketData>(pDataContent);
         
                std::cout << "sh option,time:" << data->nDataTimestamp << std::endl
                    << ",preclose:" << data->iPreSettlPrice
                    << ",open:" << data->iOpenPx << ",high:" << data->iHighPx << ",low:" << data->iLowPx << ",now:" << data->iLastPx << std::endl
                    << ",volume:" << data->iTotalVolumeTrade << ",value:" << data->iTotalValueTrade << std::endl
                    << "bid size:" << arrToStr<T_I64>(data->iBidSize, sizeof(data->iBidSize) / sizeof(T_I64)) << std::endl
                    << "bid price:" << arrToStr<T_I64>(data->iBidPx, sizeof(data->iBidPx) / sizeof(T_I64)) << std::endl
                    << "offer size:" << arrToStr<T_I64>(data->iOfferSize, sizeof(data->iOfferSize) / sizeof(T_I64)) << std::endl
                    << "offer px:" << arrToStr<T_I64>(data->iOfferPx, sizeof(data->iOfferPx) / sizeof(T_I64))
                    << std::endl;
                break;
            }

            case 10001://hk JC
            {
                t_securitydefine *d = reinterpret_cast<t_securitydefine *>(pDataContent);
                std::cout << "hk JC,code:" << d->uSecurityCode << std::endl
                    << ",market:" << std::string(d->sMarketCode, sizeof(d->sMarketCode)) << ",ISIN:" << std::string(d->sISINCode, sizeof(d->sISINCode)) << std::endl
                    << "filler:" << std::string(d->sFiller1, sizeof(d->sFiller1)) << ",spread:" << std::string(d->sSpreadTableCode, sizeof(d->sSpreadTableCode))
                    << ",short:" << std::string(d->sSecurityShortName, sizeof(d->sSecurityShortName)) << ",currency:" << std::string(d->sCurrencyCode, sizeof(d->sCurrencyCode)) << std::endl
                    << "ft:" << arrToStr<T_U8>(d->usGCCSName, sizeof(d->usGCCSName) / sizeof(T_U8)) << ",jt:" << arrToStr<T_U8>(d->usGBName, sizeof(d->usGBName) / sizeof(T_U8)) << std::endl
                    << "uLotSize:" << d->uLotSize << ",sFiller12:" << d->sFiller12 << ",preclose:" << d->iPrelosePrice << ",cVCMFlag~cFiller3" << arrToStr<char>(&(d->cVCMFlag), &(d->cFiller3) - &(d->cVCMFlag) + 1) << std::endl
                    << "uListingDate:" << d->uListingDate << ",uDelistingDate:" << d->uDelistingDate << ",uMaturityDate:" << d->uMaturityDate
                    << std::endl;
                break;
            }

            case 10002://hk L2
            {
                POMDMSGEX_LEVEL2 d = reinterpret_cast<POMDMSGEX_LEVEL2>(pDataContent);
                time_t rawtime = d->ltime / 1000000000;//½«ÄÉÃë×ª»¯ÎªÃë 10µÄ9´Î·½
                std::cout << "hk level2 " 
                    << ",code:" << d->uSecurityCode << std::endl
                    << "preclose:" << d->iPreClosePrice << ",price:" << d->iPrice << std::endl
                    << "volume:" << d->ulSharesTraded << ",turnover:" << d->lTurnover << std::endl
                    << ",high:" << d->iHighPrice << ",low:" << d->iLowPrice << ",last:" << d->iLastPrice << ",vwap:" << d->iVWAP << std::endl
                    << "price b:" << arrToStr<T_I32>(d->iPrice_b, sizeof(d->iPrice_b) / sizeof(T_I32)) << std::endl
                    << "bid price:" << arrToStr<T_U64>(d->uQuantity_b, sizeof(d->uQuantity_b) / sizeof(T_U64)) << std::endl
                    << "offer size:" << arrToStr<T_I32>(d->iPrice_s, sizeof(d->iPrice_s) / sizeof(T_I32)) << std::endl
                    << "offer px:" << arrToStr<T_U64>(d->uQuantity_s, sizeof(d->uQuantity_s) / sizeof(T_U64))
                    << std::endl;
                break;
            }

            case 10003://hk HL HK.JPY-HKD.HL todo
            {
                OMDMSG_CURRENCERATE *d = reinterpret_cast<OMDMSG_CURRENCERATE*>(pDataContent);
                std::cout << "HK HL,1 " << d->sCurrencyCode << " = " << d->uCurrencyRate / float(10000) << "HKD"
                    << std::endl;
                break;
            }

            case 10004://hk level1
            {
                POMDMSGEX_LEVEL1 d = reinterpret_cast<POMDMSGEX_LEVEL1>(pDataContent);
                std::cout << "hk level1 ,time:" << d->ltime << std::endl
                    << ",code:" << d->uSecurityCode << std::endl
                    << "preclose:" << d->iPreClosePrice << ",price:" << d->iPrice << std::endl
                    << "volume:" << d->ulSharesTraded << ",turnover:" << d->lTurnover << std::endl
                    << ",high:" << d->iHighPrice << ",low:" << d->iLowPrice << ",last:" << d->iLastPrice << ",vwap:" << d->iVWAP << std::endl
                    << "price b:" << arrToStr<T_I32>(d->iPrice_b, sizeof(d->iPrice_b) / sizeof(T_I32)) << std::endl
                    << "bid price:" << arrToStr<T_U64>(d->uQuantity_b, sizeof(d->uQuantity_b) / sizeof(T_U64)) << std::endl
                    << "offer size:" << arrToStr<T_I32>(d->iPrice_s, sizeof(d->iPrice_s) / sizeof(T_I32)) << std::endl
                    << "offer px:" << arrToStr<T_U64>(d->uQuantity_s, sizeof(d->uQuantity_s) / sizeof(T_U64))
                    << std::endl;
                break;
            }

            case 10005:
            {
                OMDMSG_INDEXDATA* d = reinterpret_cast<OMDMSG_INDEXDATA*>(pDataContent);
                std::cout << "recv size:" << ptag->MsgDataSize << ",stuct size:" << sizeof(OMDMSG_INDEXDATA) << std::endl;
                std::cout << d->nActionDay << std::endl;
            }

            case 10010://hk sp
            {
                t_closeprice *d = reinterpret_cast<t_closeprice*>(pDataContent);
                std::cout << "HK SP ,code:" << d->uSecurityCode << std::endl
                    << "price:" << d->iPrice << ",uNumberOfTrades:" << d->uNumberOfTrades
                    << std::endl;
                break;
            }

            case 10011://hk JD
            {
                POMDMSGEX_BROKERQUEUE d = reinterpret_cast<POMDMSGEX_BROKERQUEUE>(pDataContent);
                std::cout << "hk JD " << std::endl
                    << ",code:" << d->uSecurityCode << std::endl
                    << "ask time:" << d->nAskTime << " " << d->nAskBrokers << ",bid time:" << d->nBidTime << " " << d->nBidBrokers << std::endl
                    << "ask broker:" << arrToStr<T_U16>(d->usAskBroker, sizeof(d->usAskBroker) / sizeof(T_U16)) << std::endl
                    << "ask price:" << arrToStr<T_U8>(d->ucAskPriceLevel, sizeof(d->ucAskPriceLevel) / sizeof(T_U8)) << std::endl
                    << "bid broker:" << arrToStr<T_U16>(d->usBidBroker, sizeof(d->usBidBroker) / sizeof(T_U16)) << std::endl
                    << "bid price:" << arrToStr<T_U8>(d->ucBidPriceLevel, sizeof(d->ucBidPriceLevel) / sizeof(T_U8))
                    << std::endl;
                break;
            }

            case 11001://szop JC
            {
                break;
            }

            case 11002://szop L1
            {
                //PSZOP_MARKETDATA d = reinterpret_cast<PSZOP_MARKETDATA>(pDataContent);
                break;
            }

            case 12001://sh hk L1
            {
                PSHHK_StockMarketData d = reinterpret_cast<PSHHK_StockMarketData>(pDataContent);
                std::cout << "sh hk L1,time:" << d->nTime << std::endl
                    << "pre close:" << d->iPrelosePrice << ",normianl:" << d->iNorminalPx << std::endl
                    << "high:" << d->iHighPx << ",low:" << d->iLowPx << ",last:" << d->iLastPx << std::endl
                    << "shares:" << d->ulSharesTraded << ",turnover:" << d->lTurnover << std::endl << ",status:" << d->cTradingStatus
                    << "iPrice_b:" << arrToStr<T_I32>(d->iPrice_b, sizeof(d->iPrice_b) / sizeof(T_I32)) << std::endl
                    << "ulQuantity_b:" << arrToStr<T_U64>(d->ulQuantity_b, sizeof(d->ulQuantity_b) / sizeof(T_U64)) << std::endl
                    << "iPrice_s:" << arrToStr<T_I32>(d->iPrice_s, sizeof(d->iPrice_s) / sizeof(T_I32)) << std::endl
                    << "ulQuantity_s:" << arrToStr<T_U64>(d->ulQuantity_s, sizeof(d->ulQuantity_s) / sizeof(T_U64))
                    << std::endl;
                break;
            }

            case 13001://sz hk L1
            {
                PSZHK_StockMarketData d = reinterpret_cast<PSZHK_StockMarketData>(pDataContent);
                std::cout << "sz hk L1,time:" << d->nTime << std::endl
                    << "pre close:" << d->iPrelosePrice << ",normianl:" << d->iNorminalPx << std::endl
                    << "high:" << d->iHighPx << ",low:" << d->iLowPx << ",last:" << d->iLastPx << std::endl
                    << "shares:" << d->ulSharesTraded << ",turnover:" << d->lTurnover << std::endl << ",status:" << arrToStr<char>(d->sTradingPhraseCode, sizeof(d->sTradingPhraseCode) / sizeof(char)) << std::endl
                    << "iPrice_b:" << arrToStr<T_I32>(d->iPrice_b, sizeof(d->iPrice_b) / sizeof(T_I32)) << std::endl
                    << "ulQuantity_b:" << arrToStr<T_U64>(d->ulQuantity_b, sizeof(d->ulQuantity_b) / sizeof(T_U64)) << std::endl
                    << "iPrice_s:" << arrToStr<T_I32>(d->iPrice_s, sizeof(d->iPrice_s) / sizeof(T_I32)) << std::endl
                    << "ulQuantity_s:" << arrToStr<T_U64>(d->ulQuantity_s, sizeof(d->ulQuantity_s) / sizeof(T_U64)) << std::endl
                    << "h limit:" << d->iHighLimited << ",l limit:" << d->iLowLimited << ",complex start:" << d->lComplexEventStartTime << ",end:" << d->lComplexEventEndTime
                    << std::endl;
                break;
            }

            case 14001://INE JC todo
            {
                break;
            }

            case 14002://INE L1
            {
                PINE_FutursMarketData d = reinterpret_cast<PINE_FutursMarketData>(pDataContent);
                std::cout << "ine L1,time:" << d->nTime << ",status:" << d->nStatus << std::endl
                    << "preinterest:" << d->iPreOpenInterest << ",preclose:" << d->uPreClose << ",settleprice:" << d->uSettlePrice << std::endl
                    << "open:" << d->uOpen << ",high:" << d->uHigh << ",low:" << d->uLow << ",match:" << d->uMatch << std::endl
                    << "volume:" << d->iVolume << ",turnover:" << d->iTurnover << ",openinterest:" << d->iOpenInterest << ",close:" << d->uClose << ",settle:" << d->uSettlePrice << std::endl
                    << "h limit:" << d->uHighLimited << ",low limit:" << d->uLowLimited << std::endl
                    << ",ask price:" << arrToStr<T_U32>(d->uAskPrice, sizeof(d->uAskPrice) / sizeof(T_U32)) << std::endl
                    << ",ask vol:" << arrToStr<T_U32>(d->uAskVol, sizeof(d->uAskVol) / sizeof(T_U32)) << std::endl
                    << ",bid price:" << arrToStr<T_U32>(d->uBidPrice, sizeof(d->uBidPrice) / sizeof(T_U32)) << std::endl
                    << ",bid vol:" << arrToStr<T_U32>(d->uBidVol, sizeof(d->uBidVol) / sizeof(T_U32))
                    << std::endl;
                break;
            }

            case 15001://PT ZK
            {
                break;
            }

            case 15002://PT L1
            {
                PNQ_StockMarketData d = reinterpret_cast<PNQ_StockMarketData>(pDataContent);
                std::cout << "PT L1 time:" << d->nTime << std::endl
                    << "preclose:" << d->uPreClose << ",open:" << d->uOpen << ",high:" << d->uHigh << ",low:" << d->uLow << ",match:" << d->uMatch << std::endl
                    << "bishu:" << d->uNumTrades << ",volume:" << d->iVolume << ",turnover:" <<  d->iTurnover << std::endl
                    << "h limit:" << d->uHighLimited << ",l limit:" << d->uLowLimited << ",sy1:" << d->nSyl1 << ",sy2:" << d->nSyl2 << std::endl
                    << "sd2:" << d->nSD2 << ",pos:" << d->iPosition
                    << ",ask price:" << arrToStr<T_U32>(d->uAskPrice, sizeof(d->uAskPrice) / sizeof(T_U32)) << std::endl
                    << ",ask vol:" << arrToStr<T_U32>(d->uAskVol, sizeof(d->uAskVol) / sizeof(T_U32)) << std::endl
                    << ",bid price:" << arrToStr<T_U32>(d->uBidPrice, sizeof(d->uBidPrice) / sizeof(T_U32)) << std::endl
                    << ",bid vol:" << arrToStr<T_U32>(d->uBidVol, sizeof(d->uBidVol) / sizeof(T_U32))
                    << std::endl;
                break;
            }

            default:
            {
                std::cout << "unknow type error xx ,type=" << ptag->MsgType << std::endl;
                break;
            }
        }//end switch
    }

    void _spi_i::OnNotifyMsg(TPKG_SIP* pPkg) 
    {
        if (CPKG_LOCAL_ERR == pPkg->PkgCode) // 本地错误
        {
            TPKG_SIP_SST* p = (TPKG_SIP_SST*)pPkg;
            if (p->ErrCode == SIPE_DISCONNECT) // 连接断开
            {
                logger_t::verbose("[OnNotify] {}, {}", GetErrDes(p->ErrCode), p->Des);
                std::cout << "finish not reconnect";
            }
            else if (p->ErrCode == SIPE_CONSVRFAIL)
            {
                logger_t::verbose("[OnNotify] SIPE_CONSVRFAIL,Des:{}", p->Des);
                std::cout << "finish not reconnect";
            }
            else
            {
                logger_t::verbose("[OnNotify]{}, {}", GetErrDes(p->ErrCode), p->Des);
            }
        }
        else if (CPKG_SVRPUTMSG == pPkg->PkgCode) //数据
        {
            UI_ParseTagMsgs(
                    (TPKG_SIP_TAGMSGS*)pPkg, 
                    [](T_SIPTAGMSG* pTag, void* pParam)
                    {
                        auto spi = static_cast<_spi_i*>(pParam);
                        return spi->DoMsg(pTag);
                    }, 
                    this);
        }
        else if (CPKG_SSCTAGERRNOTIFY == pPkg->PkgCode) //订阅标签错误
        {
            TPKG_SIP_TAGERR* p = (TPKG_SIP_TAGERR*)pPkg;
            T_U16 i;
            for (i = 0; i < p->TagNum; i++)
            logger_t::verbose("[OnNotify] Tag = {}, errcode = {}, errdes = {}\n", p->TagErr[i].TagCode, p->TagErr[i].Errcode, GetErrDes(p->TagErr[i].Errcode));
        }
        else
        {
            logger_t::verbose("[OnNotify] PkgCode = {}, PkgSize = {}\n", pPkg->PkgCode, pPkg->PkgSize);
        }
    } // end OnNotifyMsg

    class _api_t
    {
        public:
            // check
            _api_t()
                : spi_(nullptr),
                  heartbeat_(0),
                  mode_(LOGIN_NR),
                  asyn_(false)
            {
            }
            // check
            ~_api_t()
            {
                UI_UnSubscribeAll(*handle_);
                UI_Disconnect(*handle_);
                UI_Close(*handle_);
            }
            // check
            void Init()
            {
                spi_->OnFrontConnected();
            }
            // check
            void RegisterSpi(_spi_i *pspi)
            {
                spi_ = pspi;
                auto handle = UI_Open(
                        [](TPKG_SIP* pPkg, CBPARAM pParam)
                        {
                            auto spi = static_cast<_spi_i*>(pParam);
                            return spi->OnNotifyMsg(pPkg);
                        }, spi_);
                handle_.reset(&handle);
                if (!handle_.get()) 
                {
                    logger_t::warn("[SIPUI MD]: ui open error");
                }
            }
            // check
            void RegisterFront(char *pszFrontAddress)
            {
                std::string ip = pszFrontAddress;
                std::string port = "";
                if (ip.substr(0, 6) == "tcp://") 
                {
                    ip = ip.substr(6);
                }
                auto pos = ip.find(':');
                if (pos != std::string::npos) 
                {
                    port = ip.substr(pos + 1);
                }
                ip = ip.substr(0, pos);
                address_ = ip;
                port_ = stoi(port);
            }

            // check
            int SubscribeMarketData(char **ppInstrumentID, int nCount)
            {
                // 每个code最多可能有五个订阅标签
                T_SSCTAG subTags[5*nCount + 1];
                memset(subTags, 0, sizeof(subTags));
                int gtag_count = 0;
                std::vector<std::string> suffix = {"L1", "L2"};
                for (int i = 0; i < nCount; ++i)
                {
                    size_t start = 0;
                    if (ppInstrumentID[i][0] == 'i')
                    {
                        start = 1;
                    }
                    auto code_exch = sepstr(&ppInstrumentID[i][start], ".");
                    assert(code_exch.size() == 2);
                    //string code = vec[0]
                    //string exch = vec[1]
                    std::string tag = code_exch[1] + "." + code_exch[0] + ".";

                    if (start == 0) 
                    {
                        for (auto str : suffix) 
                        {
                            std::string sCode = safecode(tag+str);
                            logger_t::verbose("[SIPUI] subscribe code: {}", sCode);
                            memcpy(subTags[gtag_count++].sTag, sCode.c_str(), sCode.length());
                        }
                    }
                    else 
                    {
                        assert(start == 1);
                        std::string sCode = safecode(tag+"ZK");
                        logger_t::verbose("[SIPUI] subscribe code: {}", sCode);
                        memcpy(subTags[gtag_count++].sTag, sCode.c_str(), sCode.length());
                    }
                }

                SIPRET result = UI_SubscribeTags(*handle_, &subTags[0], gtag_count);
                for (int i = 0; i < nCount; ++i)
                {
                    instr_field_t instr;
                    strcpy(instr.InstrumentID, ppInstrumentID[i]);
                    rsp_info_t rsp{result == SIPE_OK ? 0 : result};
                    strcpy(rsp.ErrorMsg, GetErrDes(result));
                    spi_->enqueue_subscribe_rsp(instr);
                    spi_->OnRspSubMarketData(&instr, &rsp, 0, true);
                }
                return 0;
            }

            // check
            int UnSubscribeMarketData(char *ppInstrumentID[], int nCount)
            {
                T_SSCTAG subTags[nCount + 1];
                memset(subTags, 0, sizeof(subTags));
                for (int i = 0; i < nCount; ++i)
                {
                    size_t start = 0;
                    if (ppInstrumentID[i][0] == 'i')
                    {
                        start = 1;
                    }
                    auto code_exch = sepstr(&ppInstrumentID[i][start], ".");
                    assert(code_exch.size() == 2);
                    //string code = vec[0]
                    //string exch = vec[1]
                    std::string tag = code_exch[1] + "." + code_exch[0] + ".";
                    if (start == 0) {
                        tag += "L1";
                    }
                    else {
                        assert(start == 1);
                        tag += "ZK";
                    }
                    std::string sCode = safecode(tag);
                    logger_t::verbose("[SIPUI] unsubscribe code: {}", sCode);
                    memcpy(subTags[i].sTag, sCode.c_str(), sCode.length());
                }
                SIPRET result = UI_UnSubscribeTags(*handle_, &subTags[0], nCount);
                if (result == SIPE_OK)
                {
                    logger_t::verbose("[SIPUI] unsubscribe succeeds.");
                    for (int i = 0; i < nCount; ++i)
                    {
                        spi_->remove_subscribe_instr(ppInstrumentID[i]);
                    }
                }
                return 0;
            }

            // check
            void Release()
            {
                delete this;
            }

            // check
            int ReqUserLogin(login_field_t *pReqUserLoginField, int nRequestID)
            {
                auto rt = UI_SetKeepAlive(*handle_,heartbeat_,30,1,3);
                logger_t::info("[SIPUI MD] set keepalive heartbeat:{}, ret:{}, {}", heartbeat_, rt, GetErrDes(rt));
                rt = UI_Connect(*handle_, address_.c_str(), port_, pReqUserLoginField->UserID, pReqUserLoginField->Password, mode_, asyn_);
                logger_t::info("[SIPUI MD] connect ret::{}, {}, asyn_:{}", rt, GetErrDes(rt), (asyn_?"true":"false"));
                if (rt != SIPE_OK) 
                {
                    logger_t::warn("[SIPUI MD] ui login error! code:", GetErrDes(rt));
                }
                else 
                {
                    logger_t::info("[SIPUI MD] ui login succeeds.");
                }
                loginrsp_field_t login_rsp;
                rsp_info_t rsp_info{rt == SIPE_OK ? 0 : rt};
                strcpy(rsp_info.ErrorMsg, GetErrDes(rt));
                spi_->OnRspUserLogin(&login_rsp, &rsp_info, 0, true);

                return 0;
            }

        private:
            _spi_i * spi_;
            std::unique_ptr<UIHANDLE> handle_;
            std::string address_;
            int port_;
            int heartbeat_;
            int mode_;
            bool asyn_;
    }; // end class _api_t

    typedef md_exchange_imp_t<_api_t, _spi_i, login_field_t, loginrsp_field_t, instr_field_t, md_data_t, rsp_info_t, to_market_data_t<md_data_t>> _imp_t;
} // end namespace

class md_exchange_t::exchange_imp_t: private _imp_t
{
    public:
        exchange_imp_t(const std::string& ip, const std::string& user, const std::string& password, const size_t& thread) 
            : _imp_t(ip, "", user, password, thread, std::vector<uint32_t> {}, std::vector<uint32_t> {}, [](){ return new _api_t(); })
        {
        }
        using _imp_t::send;
};

md_exchange_t::md_exchange_t(const std::string& ip, const std::string& user, const std::string& password, const size_t&thread) 
    : impl_(new exchange_imp_t(ip, user, password, thread))
{
}

md_exchange_t::~md_exchange_t()
{
}

void md_exchange_t::send(msg_t& req, std::shared_ptr<receptor_i> recptor)
{
    return impl_->send(req, recptor);
}

