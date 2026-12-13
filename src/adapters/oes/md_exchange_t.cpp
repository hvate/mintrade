/*
 * 2026 Hvate
 * All rights reserved.
 */

// simdjson 要在 OES SDK 之前包含：SDK 的 sutil/types.h 把 BOOL 定义成宏，会破坏 simdjson 的枚举
#include <ploutus/json/json.h>

#include <ploutus/utils/cstr_copy.h>
#include "md_exchange_t.h"
#include "mds_ini.h"

#include <mds_api/mds_api.h>
#include <mds_api/parser/json_parser/mds_json_parser.h>

#include <ploutus/exchange/ftdc/md_exchange_imp_t.h>

#include <boost/filesystem.hpp>
#include "ini_file.hpp"

#include <cstring>
#include <map>
#include <mutex>
#include <thread>
#include <atomic>
#include <condition_variable>

using namespace oes;
using namespace ploutus::exchange::ftdc;
using ploutus::protobuf::msg_t;
namespace json = ploutus::json;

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
                void operator()(market_data_t& to, const mds_data_t& from, uint64_t nano_since_epoch)
                {
                    to.set_contract(from.InstrumentID);
                    to.mutable_timestamps()->set_exchange(calendar_time_t(md_traits<mds_data_t>::to_date(from), md_traits<mds_data_t>::to_time(from)).nano_since_epoch());
                    to.mutable_timestamps()->set_dataserver(nano_since_epoch);
                    to.set_tradingday(md_day_traits<mds_data_t>::to_trade_day(from));
                }
            };
            
            template<>
            struct to_market_data_t<mds_data_t> : public to_core_market_data_t<mds_data_t>
            {
                
                void operator()(market_data_t& to, const mds_data_t& from, uint64_t nano_since_epoch)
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
    
    class _api_t;

    class _spi_i
    {
        public:
            _spi_i()
              : market_data_thread_running_{false}, subscribe_rsp_thread_running_{true}, subscribe_rsp_thread_(&_spi_i::subscribe_rsp_worker, this)
            {
            }

            virtual void OnFrontConnected() = 0;
            virtual void OnFrontDisconnected(int nReason) = 0;
            virtual void OnRtnDepthMarketData(mds_data_t* pDepthMarketData) = 0;
            virtual void OnRspUserLogin(loginrsp_field_t* pRspUserLogin, rsp_info_t* pRspInfo, int nRequestID, bool bIsLast) = 0;
            virtual void OnRspSubMarketData(instr_field_t* pSpecificInstrument, rsp_info_t* pRspInfo, int nRequestID, bool bIsLast) = 0;

            virtual ~_spi_i()
            {
                if (subscribe_rsp_thread_running_)
                {
                    subscribe_rsp_thread_running_ = false;
                    cv_.notify_all();
                    subscribe_rsp_thread_.join();
                }

                if (market_data_thread_running_)
                {
                    market_data_thread_running_ = false;
                    market_data_thread_.join();
                }
            }
            
            void enqueue_subscribe_rsp(instr_field_t instr, rsp_info_t rsp)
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

                    subscribe_rsps_.push_back(std::make_pair(instr, rsp));
                    instr2total_volume_[std::string(instr.InstrumentID)+".10"] = 0;
                    instr2total_value_[std::string(instr.InstrumentID)+".10"] = 0;
                    instr2total_volume_[std::string(instr.InstrumentID)+".20"] = 0;
                    instr2total_value_[std::string(instr.InstrumentID)+".20"] = 0;
                }

                cv_.notify_one();
            }

            bool volume_process(const std::string& instr, int64_t total_volume, int64_t& volume)
            {
                std::unique_lock<std::mutex> lock(mutex_);
                if (instr2total_volume_.find(instr) != instr2total_volume_.end())
                {
                    PLOUTUS_LOGD("[oes] found {}, total_volume {}", instr, total_volume);
                    if (instr2total_volume_[instr] == 0)
                    {
                        instr2total_volume_[instr] = total_volume;
                        return false;
                    }

                    PLOUTUS_LOGD("[oes] found twice {}", instr);
                    volume = total_volume - instr2total_volume_[instr];
                    instr2total_volume_[instr] = total_volume;
                    return true;
                }
                return false;
            }

            bool value_process(const std::string& instr, int64_t total_value, int64_t& value)
            {
                std::unique_lock<std::mutex> lock(mutex_);
                if (instr2total_value_.find(instr) != instr2total_value_.end())
                {
                    PLOUTUS_LOGD("[oes] found {}, total_value {}", instr, total_value);
                    if (instr2total_value_[instr] == 0)
                    {
                        instr2total_value_[instr] = total_value;
                        return false;
                    }

                    PLOUTUS_LOGD("[oes] found twice {}", instr);
                    value = total_value - instr2total_value_[instr];
                    instr2total_value_[instr] = total_value;
                    return true;
                }
                return false;
            }

            void remove_subscribe_instr(const std::string& instr)
            {
                std::unique_lock<std::mutex> lock(mutex_);
                instr2total_volume_.erase(instr+".10");
                instr2total_value_.erase(instr+".10");
                instr2total_volume_.erase(instr+".20");
                instr2total_value_.erase(instr+".20");
            }

        private:
            void subscribe_rsp_worker()
            {
                std::vector<std::pair<instr_field_t, rsp_info_t>> rsps;
                while (true)
                {
                    {
                        std::unique_lock<std::mutex> lock(mutex_);
                        cv_.wait(lock, [this] { return !subscribe_rsp_thread_running_ || !subscribe_rsps_.empty(); });
                        if (!subscribe_rsp_thread_running_) return;

                        rsps.clear();
                        rsps.swap(subscribe_rsps_);
                    }

                    for (auto& rsp : rsps)
                    {
                        auto instr = rsp.first;
                        auto rsp_info = rsp.second;
                        OnRspSubMarketData(&instr, &rsp_info, 0, true);
                    }
                }
            }

            void market_data_worker()
            {
                const int32_t TIMEOUT_MS = 5000;
                while (market_data_thread_running_)
                {
                    int32_t ret = 0;
                    try
                    {
                        if (tcp_channel_)
                        {
                            MdsApi_SendHeartbeat(tcp_channel_);
                            ret = MdsApi_WaitOnMsg(
                                    tcp_channel_,
                                    TIMEOUT_MS,
                                    [](
                                        MdsApiSessionInfoT* pSessionInfo,
                                        SMsgHeadT* pMsgHead,
                                        void* pMsgBody,
                                        void* pCallback)
                                    {
                                        auto spi = static_cast<_spi_i*>(pCallback);
                                        return spi->market_data_callback(pSessionInfo, pMsgHead, pMsgBody);
                                    },
                                    this);
                        }
                        else
                        {
                            assert(udp_channel_);
                            ret = MdsApi_WaitOnUdpChannelGroup(
                                    udp_channel_,
                                    TIMEOUT_MS,
                                    [](
                                        MdsApiSessionInfoT* pSessionInfo,
                                        SMsgHeadT* pMsgHead,
                                        void* pMsgBody,
                                        void* pCallback)
                                    {
                                        auto spi = static_cast<_spi_i*>(pCallback);
                                        return spi->market_data_callback(pSessionInfo, pMsgHead, pMsgBody);
                                    },
                                    this,
                                    nullptr);
                        }

                        if (ret < 0)
                        {
                            PLOUTUS_LOGW("[oes] unexpected error code {}", ret);
                        }
                    }
                    catch (...)
                    {
                        PLOUTUS_LOGW("[oes] unexpected exception!");
                    }
                }
            }
            friend class _api_t;
            void start_listen_tcp(MdsApiSessionInfoT* pTcpChannel)
            {
                if (market_data_thread_running_ == false)
                {
                    tcp_channel_ = pTcpChannel;
                    market_data_thread_running_ = true;
                    market_data_thread_ = std::thread(&_spi_i::market_data_worker, this);
                }
            }

            void start_listen_udp(MdsApiChannelGroupT* pUdpChannel)
            {
                if (market_data_thread_running_ == false)
                {
                    udp_channel_ = pUdpChannel;
                    market_data_thread_running_ = true;
                    market_data_thread_ = std::thread(&_spi_i::market_data_worker, this);
                }
            }
           
            int32 ProcessL1MarketData(const json::element_t& root)
            {
                std::string instr = json::as_int(root["head"]["mdProductType"]) != 1 ? "i" : "";
                instr += json::as_string(root["body"]["SecurityID"]);
                instr += json::as_int(root["head"]["exchId"]) == 1 ? ".SH" : ".SZ";
                int64_t total_volume = json::as_int(root["body"]["TotalVolumeTraded"]);
                int64_t volume = 0;
                int64_t total_value = json::as_int64(root["body"]["TotalValueTraded"]);
                int64_t turnover = 0;
                
                double RATIO = 10000.0;
                mds_data_t md;
                md.DataType = MDS_L1_SNAPSHOT;
                ploutus::utils::copy_cstr(md.InstrumentID, instr);
                assert(instr.size() < sizeof(md.InstrumentID));
                md.SnapShot.LastPrice = json::as_int64(root["body"]["TradePx"]) / RATIO;
                md.SnapShot.PrevClosePx = json::as_int64(root["body"]["PrevClosePx"]) / RATIO;
                md.SnapShot.TotalVolume = total_volume;
                md.SnapShot.TotalTurnover = total_value / RATIO;
                std::string sub_instr = instr + ".10";
                if (volume_process(sub_instr, total_volume, volume)) md.SnapShot.Volume = volume;

                if (value_process(sub_instr, total_value, turnover)) md.SnapShot.Turnover = turnover / RATIO;

                for (int i=0; i<=4; ++i)
                {
                    md.SnapShot.BidPrice[i] = json::as_int64(root["body"]["buySidePrices"].at(i)) / RATIO;
                    md.SnapShot.BidOrderQty[i] = json::as_int64(root["body"]["buySideVolumes"].at(i));
                    md.SnapShot.OfferPrice[i] = json::as_int64(root["body"]["sellSidePrices"].at(i)) / RATIO;
                    md.SnapShot.OfferOrderQty[i] = json::as_int64(root["body"]["sellSideVolumes"].at(i));
                }

                auto day = json::as_int(root["head"]["tradeDate"]);

                assert(day < 99999999);
                ftdc_write_yyyymmdd(md.TradingDay, day);
                ftdc_write_yyyymmdd(md.ActionDay, day);
                auto time = json::as_int(root["head"]["updateTime"]);
                auto hour = time / 10000000;
                time = time % 10000000;
                auto min = time / 100000;
                time = time % 100000;
                auto sec = time / 1000;
                ftdc_write_hms(md.UpdateTime, hour, min, sec);
                md.UpdateMillisec = time % 1000;
                OnRtnDepthMarketData(&md);
                PLOUTUS_LOGD(
                        "[oes] inst={},\n"
                        "price={},\n"
                        "total_volume={},\n"
                        "total_turnover={},\n"
                        "volume={},\n"
                        "turnover={},\n"
                        "day={},\n"
                        "time={},\n"
                        "mili={}\n",
                        md.InstrumentID,
                        md.SnapShot.LastPrice,
                        md.SnapShot.TotalVolume,
                        md.SnapShot.TotalTurnover,
                        md.SnapShot.Volume,
                        md.SnapShot.Turnover,
                        md.TradingDay,
                        md.UpdateTime,
                        md.UpdateMillisec);
                return 0;
            }
            
            int32 ProcessIndexData(const json::element_t& root)
            {
                std::string instr = json::as_int(root["head"]["mdProductType"]) != 1 ? "i" : "";
                instr += json::as_string(root["body"]["SecurityID"]);
                instr += json::as_int(root["head"]["exchId"]) == 1 ? ".SH" : ".SZ";
                int64_t total_volume = json::as_int64(root["body"]["TotalVolumeTraded"]);
                double RATIO = 10000.0;
                mds_data_t md;
                ploutus::utils::copy_cstr(md.InstrumentID, instr);
                assert(instr.size() < sizeof(md.InstrumentID));
                md.SnapShot.LastPrice = json::as_int64(root["body"]["LastIdx"]) / RATIO;
                md.SnapShot.TotalVolume = total_volume;
                md.SnapShot.TotalTurnover = json::as_int64(root["body"]["TotalValueTraded"]) / RATIO;
                md.SnapShot.PrevClosePx = json::as_int64(root["body"]["PrevClosePx"]) / RATIO;

                auto day = json::as_int(root["head"]["tradeDate"]);
                assert(day < 99999999);
                ftdc_write_yyyymmdd(md.TradingDay, day);
                ftdc_write_yyyymmdd(md.ActionDay, day);
                auto time = json::as_int(root["head"]["updateTime"]);
                auto hour = time / 10000000;
                time = time % 10000000;
                auto min = time / 100000;
                time = time % 100000;
                auto sec = time / 1000;
                ftdc_write_hms(md.UpdateTime, hour, min, sec);
                md.UpdateMillisec = time % 1000;
                OnRtnDepthMarketData(&md);
                PLOUTUS_LOGD(
                        "[oes] inst={},\n"
                        "price={},\n"
                        "volume={},\n"
                        "day={},\n"
                        "time={},\n"
                        "mili={}\n",
                        md.InstrumentID,
                        md.SnapShot.LastPrice,
                        md.SnapShot.TotalVolume,
                        md.TradingDay,
                        md.UpdateTime,
                        md.UpdateMillisec);
                return 0;
            }
            
            int32 ProcessL2MarketData(const json::element_t& root)
            {
                std::string instr = json::as_string(root["body"]["SecurityID"]);
                instr += json::as_int(root["head"]["exchId"]) == 1 ? ".SH" : ".SZ";
                int64_t total_volume = json::as_int(root["body"]["TotalVolumeTraded"]);
                int64_t volume = 0;
                int64_t total_value = json::as_int64(root["body"]["TotalValueTraded"]);
                int64_t turnover = 0;
                double RATIO = 10000.0;
                mds_data_t md;
                md.DataType = MDS_L2_SNAPSHOT;
                ploutus::utils::copy_cstr(md.InstrumentID, instr);
                assert(instr.size() < sizeof(md.InstrumentID));
                md.SnapShot.LastPrice = json::as_int64(root["body"]["TradePx"]) / RATIO;
                md.SnapShot.PrevClosePx = json::as_int64(root["body"]["PrevClosePx"]) / RATIO;
                md.SnapShot.TotalVolume = total_volume;
                md.SnapShot.TotalTurnover = total_value / RATIO;
                std::string sub_instr = instr + ".20";
                if (volume_process(sub_instr, total_volume, volume)) md.SnapShot.Volume = volume;

                if (value_process(sub_instr, total_value, turnover)) md.SnapShot.Turnover = turnover / RATIO;
                
                md.L2SnapShot.TotalBidQty = json::as_int64(root["body"]["TotalBidQty"]);
                md.L2SnapShot.TotalOfferQty = json::as_int64(root["body"]["TotalOfferQty"]);
                md.L2SnapShot.WeightedAvgBidPrice = json::as_int64(root["body"]["WeightedAvgBidPx"]);
                md.L2SnapShot.WeightedAvgOfferPrice = json::as_int64(root["body"]["WeightedAvgOfferPx"]);
                md.L2SnapShot.BidPriceLevel = json::as_int64(root["body"]["BidPriceLevel"]);
                md.L2SnapShot.OfferPriceLevel = json::as_int64(root["body"]["OfferPriceLevel"]);
                for (int i=0; i<10; ++i)
                {
                    md.SnapShot.BidPrice[i] = json::as_int64(root["body"]["bidPrice"].at(i)) / RATIO;
                    md.SnapShot.BidNumberOfOrders[i] = json::as_int64(root["body"]["bidNumberOfOrders"].at(i));
                    md.SnapShot.BidOrderQty[i] = json::as_int64(root["body"]["bidOrderQty"].at(i));
                    md.SnapShot.OfferPrice[i] = json::as_int64(root["body"]["offerPrice"].at(i)) / RATIO;
                    md.SnapShot.OfferNumberOfOrders[i] = json::as_int64(root["body"]["offerNumberOfOrders"].at(i));
                    md.SnapShot.OfferOrderQty[i] = json::as_int64(root["body"]["offerOrderQty"].at(i));
                }

                auto day = json::as_int(root["head"]["tradeDate"]);
                assert(day < 99999999);
                ftdc_write_yyyymmdd(md.TradingDay, day);
                ftdc_write_yyyymmdd(md.ActionDay, day);
                auto time = json::as_int(root["head"]["updateTime"]);
                auto hour = time / 10000000;
                time = time % 10000000;
                auto min = time / 100000;
                time = time % 100000;
                auto sec = time / 1000;
                ftdc_write_hms(md.UpdateTime, hour, min, sec);
                md.UpdateMillisec = time % 1000;
                OnRtnDepthMarketData(&md);
                PLOUTUS_LOGD(
                        "[oes] inst={},\n"
                        "price={},\n"
                        "total_volume={},\n"
                        "total_turnover={},\n"
                        "volume={},\n"
                        "turnover={},\n"
                        "day={},\n"
                        "time={},\n"
                        "mili={}\n",
                        md.InstrumentID,
                        md.SnapShot.LastPrice,
                        md.SnapShot.TotalVolume,
                        md.SnapShot.TotalTurnover,
                        md.SnapShot.Volume,
                        md.SnapShot.Turnover,
                        md.TradingDay,
                        md.UpdateTime,
                        md.UpdateMillisec);
                return 0;
            }
            
            int32 ProcessL2BestOrderMarketData(const json::element_t& root)
            {
                std::string instr = json::as_string(root["body"]["SecurityID"]);
                instr += json::as_int(root["head"]["exchId"]) == 1 ? ".SH" : ".SZ";
                double RATIO = 10000.0;
                mds_data_t md;
                md.DataType = MDS_L2_BEST_ORDER;
                ploutus::utils::copy_cstr(md.InstrumentID, instr);
                assert(instr.size() < sizeof(md.InstrumentID));
                md.L2BestOrder.BestBidPrice = json::as_int64(root["body"]["BestBidPrice"]) / RATIO;
                md.L2BestOrder.BestOfferPrice = json::as_int64(root["body"]["BestOfferPrice"]) / RATIO;
                md.L2BestOrder.NoBidOrders = json::as_int64(root["body"]["NoBidOrders"]);
                md.L2BestOrder.NoOfferOrders = json::as_int64(root["body"]["NoOfferOrders"]);
                for (int i=0; i<50; ++i)
                {
                    md.L2BestOrder.BidOrderQty[i] = json::as_int64(root["body"]["BestBidOrders"].at(i));
                    md.L2BestOrder.OfferOrderQty[i] = json::as_int64(root["body"]["BestOfferOrders"].at(i));
                }

                auto day = json::as_int(root["head"]["tradeDate"]);

                assert(day < 99999999);
                ftdc_write_yyyymmdd(md.TradingDay, day);
                ftdc_write_yyyymmdd(md.ActionDay, day);
                auto time = json::as_int(root["head"]["updateTime"]);
                auto hour = time / 10000000;
                time = time % 10000000;
                auto min = time / 100000;
                time = time % 100000;
                auto sec = time / 1000;
                ftdc_write_hms(md.UpdateTime, hour, min, sec);
                md.UpdateMillisec = time % 1000;
                OnRtnDepthMarketData(&md);
                PLOUTUS_LOGD(
                        "[oes] inst={},\n"
                        "day={},\n"
                        "time={},\n"
                        "mili={}\n",
                        md.InstrumentID,
                        md.TradingDay,
                        md.UpdateTime,
                        md.UpdateMillisec);
                return 0;
            }

            int32 ProcessL2OrderMarketData(const json::element_t& root)
            {
                std::string instr = json::as_string(root["SecurityID"]);
                instr += json::as_int(root["exchId"]) == 1 ? ".SH" : ".SZ";
                mds_data_t md;
                md.DataType = MDS_L2_ORDER;
                ploutus::utils::copy_cstr(md.InstrumentID, instr);
                assert(instr.size() < sizeof(md.InstrumentID));
                
                std::string side = json::as_string(root["Side"]);
                ploutus::utils::copy_cstr(md.L2Order.Side, side);
                assert(side.size() < sizeof(md.L2Order.Side));
                
                std::string orderType = json::as_string(root["OrderType"]);
                ploutus::utils::copy_cstr(md.L2Order.OrderType, orderType);
                assert(orderType.size() < sizeof(md.L2Order.OrderType));
                md.L2Order.SeqNum = json::as_int64(root["ApplSeqNum"]);

                double RATIO = 10000.0;
                md.L2Order.Price = json::as_int64(root["Price"]) / RATIO;
                md.L2Order.OrderQty = json::as_int64(root["OrderQty"]);
                auto day = json::as_int(root["tradeDate"]);
                assert(day < 99999999);
                ftdc_write_yyyymmdd(md.TradingDay, day);
                ftdc_write_yyyymmdd(md.ActionDay, day);
                auto time = json::as_int(root["TransactTime"]);
                auto hour = time / 10000000;
                time = time % 10000000;
                auto min = time / 100000;
                time = time % 100000;
                auto sec = time / 1000;
                ftdc_write_hms(md.UpdateTime, hour, min, sec);
                md.UpdateMillisec = time % 1000;
                OnRtnDepthMarketData(&md);
                PLOUTUS_LOGD(
                        "[oes] inst={},\n"
                        "day={},\n"
                        "time={},\n"
                        "mili={}\n",
                        md.InstrumentID,
                        md.TradingDay,
                        md.UpdateTime,
                        md.UpdateMillisec);
                return 0;
            }

            int32 ProcessL2TradeMarketData(const json::element_t& root)
            {
                std::string instr = json::as_string(root["SecurityID"]);
                instr += json::as_int(root["exchId"]) == 1 ? ".SH" : ".SZ";
                mds_data_t md;
                md.DataType = MDS_L2_TRADE;
                ploutus::utils::copy_cstr(md.InstrumentID, instr);
                assert(instr.size() < sizeof(md.InstrumentID));
                
                std::string execType = json::as_string(root["ExecType"]);
                ploutus::utils::copy_cstr(md.L2Trade.ExecType, execType);
                assert(execType.size() < sizeof(md.L2Trade.ExecType));
                
                double RATIO = 10000.0;
                md.L2Trade.TradePrice = json::as_int64(root["TradePrice"]) / RATIO;
                md.L2Trade.TradeQty = json::as_int64(root["TradeQty"]);
                md.L2Trade.TradeMoney = json::as_int64(root["TradeMoney"]) / RATIO;
                md.L2Trade.SeqNum = json::as_int64(root["ApplSeqNum"]);
                md.L2Trade.BidSeqNum = json::as_int64(root["BidApplSeqNum"]);
                md.L2Trade.OfferSeqNum = json::as_int64(root["OfferApplSeqNum"]);
                
                auto day = json::as_int(root["tradeDate"]);
                assert(day < 99999999);
                ftdc_write_yyyymmdd(md.TradingDay, day);
                ftdc_write_yyyymmdd(md.ActionDay, day);
                auto time = json::as_int(root["TransactTime"]);
                auto hour = time / 10000000;
                time = time % 10000000;
                auto min = time / 100000;
                time = time % 100000;
                auto sec = time / 1000;
                ftdc_write_hms(md.UpdateTime, hour, min, sec);
                md.UpdateMillisec = time % 1000;
                OnRtnDepthMarketData(&md);
                PLOUTUS_LOGD(
                        "[oes] inst={},\n"
                        "day={},\n"
                        "time={},\n"
                        "mili={}\n",
                        md.InstrumentID,
                        md.TradingDay,
                        md.UpdateTime,
                        md.UpdateMillisec);
                return 0;
            }
            
            int32 market_data_callback(
                    MdsApiSessionInfoT* pSessionInfo,
                    SMsgHeadT* pMsgHead,
                    void* pMsgBody)
            {
                PLOUTUS_LOGD("[oes] market_data_callback msgId {:d}", pMsgHead->msgId);
                if (pMsgHead->msgId < 10)
                {
                    //ignore non-market-data
                    return 0;
                }
                char encodeBuf[8192] = {0};
                char* pStrMsg = (char*) NULL;

                if (pSessionInfo->protocolType == SMSG_PROTO_BINARY)
                {
                    // 将行情消息转换为JSON格式的文本数据
                    pStrMsg = (char*) MdsJsonParser_EncodeRsp(
                            pMsgHead, (MdsMktRspMsgBodyT*) pMsgBody,
                            encodeBuf, sizeof(encodeBuf),
                            pSessionInfo->channel.remoteAddr);
                    if (!pStrMsg)
                    {
                        PLOUTUS_LOGE("[oes] receive market_data_t fail"
                                "msgFlag={} msgType={} msgSize={}",
                                pMsgHead->msgFlag, pMsgHead->msgId, pMsgHead->msgSize);
                        return EBADMSG;
                    }

                    const size_t length = std::strlen(pStrMsg);
                    PLOUTUS_LOGD("[oes] stock msg={}", pStrMsg);
                    // 每个线程一个解析器，复用内部缓冲；文本按需拷到带填充的缓冲里再解析
                    static thread_local simdjson::dom::parser parser;
                    json::element_t root;
                    if (parser.parse(pStrMsg, length).get(root))
                    {
                        PLOUTUS_LOGE("[oes] cannot parse the received data");
                        //logger_t::print("", logger_t::level_t::NONE);
                    }
                    else
                    {
                        switch (pMsgHead->msgId)
                        {
                            case MDS_MSGTYPE_MARKET_DATA_SNAPSHOT_FULL_REFRESH:
                                ProcessL1MarketData(root);
                                break;
                            case MDS_MSGTYPE_L2_MARKET_DATA_SNAPSHOT:
                                ProcessL2MarketData(root);
                                break;
                            case MDS_MSGTYPE_L2_BEST_ORDERS_SNAPSHOT:
                                ProcessL2BestOrderMarketData(root);
                                break;
                            case MDS_MSGTYPE_L2_TRADE:
                                ProcessL2TradeMarketData(root);
                                break;
                            case MDS_MSGTYPE_L2_ORDER:
                                ProcessL2OrderMarketData(root);
                                break;
                            case MDS_MSGTYPE_OPTION_SNAPSHOT_FULL_REFRESH:
                            case MDS_MSGTYPE_INDEX_SNAPSHOT_FULL_REFRESH:
                                ProcessIndexData(root);
                                break;
                                // all data snapshot
                                //return _MdsApiSample_OnSnapshotFullRefresh(
                                //       pSessionInfo, pMsgHead, &pRspMsg->mktDataSnapshot);
                            default:
                                return 0;
                        }
                    }
                }
                else
                {
                    pStrMsg = (char*) pMsgBody;
                }
                
                if (pMsgHead->msgSize > 0) {
                    pStrMsg[pMsgHead->msgSize - 1] = '\0';
                    PLOUTUS_LOGD( "[oes] " \
                            "\"msgType\":{}, " \
                            "\"mktData\":{}" \
                            "\n",
                            int(pMsgHead->msgId),
                            pStrMsg);
                }
                return 0;
            }

        private:
            std::atomic<bool> market_data_thread_running_;
            MdsApiSessionInfoT* tcp_channel_ = nullptr;
            MdsApiChannelGroupT* udp_channel_ = nullptr;
            std::thread market_data_thread_;
            std::vector<std::pair<instr_field_t, rsp_info_t>> subscribe_rsps_;
            std::mutex mutex_;
            std::condition_variable cv_;
            std::atomic<bool> subscribe_rsp_thread_running_;
            std::map<std::string, int64_t> instr2total_volume_;
            std::map<std::string, int64_t> instr2total_value_;
            std::thread subscribe_rsp_thread_;
    };

    class _api_t
    {
        public:
            _api_t()
              : spi_(nullptr), m_tmp_ini((boost::filesystem::temp_directory_path() / boost::filesystem::unique_path()).string() + ".ini")
            {
                auto tmp = boost::filesystem::temp_directory_path();
                {
                    std::ofstream ofs(m_tmp_ini, std::ofstream::trunc);
                    ofs.write(MDS_INI_TEMPLATE, strlen(MDS_INI_TEMPLATE));
                }

                read_ini(m_tmp_ini, m_tree);
            }

            ~_api_t()
            {
                try
                {
                    boost::filesystem::remove(m_tmp_ini);
                }
                catch(...)
                {
                    // swallow on purpose
                }
            }

            void Init()
            {
                spi_->OnFrontConnected();
            }

            void RegisterSpi(_spi_i* pspi)
            {
                spi_ = pspi;
            }

            void RegisterFront(char* pszFrontAddress)
            {
                m_tree.put(ini_file::path_type{"mds_client/tcpServer", '/'}, pszFrontAddress);
            }

            int SubscribeMarketData(char** ppInstrumentID, int nCount)
            {
                std::string stock_string;
                std::string index_string;
                for (int i = 0; i < nCount; ++i)
                {
                    size_t start = 0;
                    std::string* list = &stock_string;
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
                    *list += ", ";
                    *list += &ppInstrumentID[i][start];
                }

                PLOUTUS_LOGD("[oes] stock_string={}", stock_string);
                PLOUTUS_LOGD("[oes] index_string={}", index_string);
                bool result = true;
                if (!stock_string.empty())
                {
                    result =
                        MdsApi_IsValidTcpChannel(&cli_.tcpChannel)
                        ?  MdsApi_SubscribeByString(
                                &cli_.tcpChannel,
                                stock_string.c_str(),
                                (char*) NULL,
                                MDS_EXCH_SSE,
                                MDS_SECURITY_TYPE_STOCK,
                                MDS_SUB_MODE_APPEND,
                                MDS_SUB_DATA_TYPE_L1_SNAPSHOT
                                | MDS_SUB_DATA_TYPE_L2_SNAPSHOT
                                | MDS_SUB_DATA_TYPE_L2_BEST_ORDERS
                                | MDS_SUB_DATA_TYPE_L2_ORDER
                                | MDS_SUB_DATA_TYPE_L2_TRADE)
                                  : true;
                                    PLOUTUS_LOGD("[oes] subscribe stock by string result={}", result);
                }

                if (!index_string.empty())
                {
                    result =
                        MdsApi_IsValidTcpChannel(&cli_.tcpChannel)
                        ?  MdsApi_SubscribeByString(
                                &cli_.tcpChannel,
                                index_string.c_str(),
                                (char*) NULL,
                                MDS_EXCH_SSE,
                                MDS_SECURITY_TYPE_INDEX,
                                MDS_SUB_MODE_APPEND,
                                MDS_SUB_DATA_TYPE_L1_SNAPSHOT)
                                  : result;
                                    PLOUTUS_LOGD("[oes] subscribe index by string result={}", result);
                }

                for (int i = 0; i < nCount; ++i)
                {
                    instr_field_t instr;
                    ploutus::utils::copy_cstr(instr.InstrumentID, ppInstrumentID[i]);
                    rsp_info_t rsp{result ? 0 : SPK_GET_ERRNO(), {}};
                    ploutus::utils::copy_cstr(rsp.ErrorMsg, "Subscribe Failure.");
                    spi_->enqueue_subscribe_rsp(instr, rsp);
                }
                return 0;
            }

            int UnSubscribeMarketData(char* ppInstrumentID[], int nCount)
            {
                std::string stock_string;
                std::string index_string;
                for (int i = 0; i < nCount; ++i)
                {
                    size_t start = 0;
                    std::string* list = &stock_string;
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
                    *list += ", ";
                    *list += &ppInstrumentID[i][start];
                }
                bool result = true;
                if (!stock_string.empty())
                {
                    result = MdsApi_IsValidTcpChannel(&cli_.tcpChannel)
                    ? MdsApi_SubscribeByString(
                            &cli_.tcpChannel,
                            stock_string.c_str(),
                            (char*) NULL,
                            MDS_EXCH_SSE,
                            MDS_SECURITY_TYPE_STOCK,
                            MDS_SUB_MODE_DELETE,
                            MDS_SUB_DATA_TYPE_L1_SNAPSHOT
                            | MDS_SUB_DATA_TYPE_L2_SNAPSHOT
                            | MDS_SUB_DATA_TYPE_L2_BEST_ORDERS)
                              : true;
                }

                if (!index_string.empty())
                {
                    result = MdsApi_IsValidTcpChannel(&cli_.tcpChannel)
                    ? MdsApi_SubscribeByString(
                            &cli_.tcpChannel,
                            index_string.c_str(),
                            (char*) NULL,
                            MDS_EXCH_SSE,
                            MDS_SECURITY_TYPE_INDEX,
                            MDS_SUB_MODE_DELETE,
                            MDS_SUB_DATA_TYPE_L1_SNAPSHOT
                            | MDS_SUB_DATA_TYPE_L2_SNAPSHOT)
                              : result;
                }

                if (result)
                {
                    for (int i = 0; i < nCount; ++i)
                    {
                        spi_->remove_subscribe_instr(ppInstrumentID[i]);
                    }
                }
                return 0;
            }

            void Release()
            {
                delete this;
            }

            int ReqUserLogin(login_field_t* pReqUserLoginField, int nRequestID)
            {
                m_tree.put(
                        ini_file::path_type{"mds_client/username", '/'},
                        pReqUserLoginField->UserID);
                m_tree.put(
                        ini_file::path_type{"mds_client/password", '/'},
                        pReqUserLoginField->Password);
                write_ini(m_tmp_ini, m_tree);

                auto result = MdsApi_InitAllByConvention(&cli_, m_tmp_ini.c_str());
                using namespace std::chrono_literals;
                std::this_thread::sleep_for(5s);

                loginrsp_field_t login_rsp;
                rsp_info_t rsp_info{result ? 0 : SPK_GET_ERRNO(), {}};
                ploutus::utils::copy_cstr(rsp_info.ErrorMsg, "MDS Init Error.");
                spi_->OnRspUserLogin(&login_rsp, &rsp_info, 0, true);
                if (MdsApi_IsValidTcpChannel(&cli_.tcpChannel))
                {
                    spi_->start_listen_tcp(&cli_.tcpChannel);
                }
                else if (MdsApi_IsValidChannelGroup(&cli_.udpChannelGroup))
                {
                    spi_->start_listen_udp(&cli_.udpChannelGroup);
                }
                return 0;
            }
        private:
            _spi_i* spi_;
            MdsApiClientEnvT cli_ = {NULLOBJ_MDSAPI_CLIENT_ENV};
            ini_file m_tree;
            std::string m_tmp_ini;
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
} // namespace

class md_exchange_t::exchange_imp_t : private _imp_t
{
    public:
        exchange_imp_t(const std::string& ip, const std::string& user, const std::string& password, const size_t& thread) 
          : _imp_t(ip, "", user, password, thread, std::vector<uint32_t> { }, std::vector<uint32_t> { }, []() {return new _api_t(); })
        {
        }
        using _imp_t::send;
        using _imp_t::shutdown;
};

md_exchange_t::md_exchange_t(const std::string& ip, const std::string& user, const std::string& password, const size_t& thread) 
  : impl_(new exchange_imp_t(ip, user, password, thread))
{
}

md_exchange_t::~md_exchange_t()
{
}

void md_exchange_t::shutdown()
{
    impl_->shutdown();
}

void md_exchange_t::send(msg_t& req, std::shared_ptr<receptor_i> recptor)
{
    return impl_->send(req, recptor);
}

