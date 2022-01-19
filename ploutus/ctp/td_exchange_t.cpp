/*
 * Copyrights (c) 2014 Zhenyu Wu
 * All rights reserved.
 */
#include "td_exchange_t.h"
#include "ThostFtdcTraderApi.h"
#include <ploutus/exchange/ftdc/td_exchange_imp_t.h>
#include <ploutus/time/calendar_time_t.h>
#include <sstream>
#include <string>
#include <atomic>
#include <cmath>
#include <unordered_map>
#include <mutex>
#include <dlfcn.h>
#include <stdio.h>
#include <cstring>


using namespace ploutus::exchange::ftdc;
using namespace ctp;


namespace
{
    typedef td_exchange_imp_t<
        CThostFtdcTraderApi,
        CThostFtdcTraderSpi,
        CThostFtdcReqUserLoginField,
        CThostFtdcRspUserLoginField,
        CThostFtdcInputOrderField,
        CThostFtdcInputOrderActionField,
        CThostFtdcOrderField,
        CThostFtdcTradeField,
        CThostFtdcRspInfoField> _imp_t;
}

class td_exchange_t::exchange_imp_t : private _imp_t
{
private:
    CThostFtdcTraderApi* createTraderApi(const std::string& broker) 
    {
        CThostFtdcTraderApi* phost = nullptr;
        // 0320 is the broker id of Ronhon, dynamic load is needed 
        if  (broker.substr(0, 3) == "rh_") 
        {
            void* rhHandler = dlopen("/usr/local/lib/python2.7/dist-packages/ploutus/libthosttraderapi20190715.so", RTLD_LAZY);
            if (!rhHandler) 
            {
                std::cerr << "Failed to load so: " << dlerror() << "\n";
                return nullptr;
            }
            const char* dlsym_error = dlerror();
            typedef CThostFtdcTraderApi* (*Func_TradeApi_Create)(const char *pszFlowPath);
            Func_TradeApi_Create pCreateApiFun = (Func_TradeApi_Create) dlsym(rhHandler, "CreateFtdcTraderApi");
            dlsym_error = dlerror();
            if (dlsym_error) 
            {
                std::cerr << "Cannot load symbol create: " << dlsym_error << '\n';
                return nullptr;
            }
            phost = pCreateApiFun("");
        }
        else 
        {
            phost = CThostFtdcTraderApi::CreateFtdcTraderApi();
        }
        return phost;
    }

public:
    exchange_imp_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password)
        : exchange_imp_t(ip, broker, user, password, CThostFtdcTraderApi::CreateFtdcTraderApi())
        {
        }

    exchange_imp_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password, const std::string& appid, const std::string& authcode)
        : exchange_imp_t(ip, broker, user, password, createTraderApi(broker))
        {
            appid_ = appid;
            authcode_ = authcode;
        }

    using _imp_t::send;
    using _imp_t::run;

    virtual void OnFrontConnected() override final
    {
        logger_t::info(
            "{} penetrate testing CTP Server is connected - login (broker & user): {} & {}",
            _TDLOG, login_.BrokerID, login_.UserID);
        static const char *version = phost_->GetApiVersion();
        std::cout << "------当前版本号 ：" << version << " ------" << std::endl;
        ReqAuthenticate();
    }

    virtual void OnFrontDisconnected(int nReason) override final
    {
        logger_t::warn("{} CTP Server disconnected - login (broker & user): {} & {} - reason: {}",
            _TDLOG, login_.BrokerID, login_.UserID, nReason);
        std::cout << "ctp server disconnected, reason: " << nReason << std::endl;
    }

    virtual void OnHeartBeatWarning(int nTimeLapse) override final
    {
        logger_t::warn("{} CTP heartbeat out of time - login (broker & user): {} & {} - TimeLapse: {}",
            _TDLOG, login_.BrokerID, login_.UserID, nTimeLapse);
        std::cout << "ctp heartbeat out of time, TimeLapse: " << nTimeLapse << std::endl;
    }

    int ReqAuthenticate()
    {
        std::cout << "Authenticaion Starting" << std::endl;
        CThostFtdcReqAuthenticateField field;
        memset(&field, 0, sizeof(field));
        strcpy(field.BrokerID, login_.BrokerID);
        strcpy(field.UserID, login_.UserID);
        strcpy(field.UserProductInfo, "YYKJTRADER");
        // huatai
        //strcpy(field.AppID, "client_yykjht_1.3");
        //strcpy(field.AuthCode, "4VOKFOTL2FH9TSD5");
        // tianhong
        strcpy(field.AppID, appid_.c_str());
        strcpy(field.AuthCode, authcode_.c_str());
        std::cout << "Authenticaion Started" << std::endl;
        return phost_->ReqAuthenticate(&field, 10000);
    }

    void OnRspAuthenticate(CThostFtdcRspAuthenticateField *pRspAuthenticateField, CThostFtdcRspInfoField *pRspInfo, int nRequestID, bool bIsLast)
    {
        std::cout << "OnRspAuthenticate" << std::endl;
        if (pRspInfo != NULL && pRspInfo->ErrorID == 0)
        {
            printf("Authenticaion succeed, ErrorID=0x%04x, ErrMsg=%s\n\n",
                    pRspInfo->ErrorID,
                    pRspInfo->ErrorMsg);
            set_loginreq_field(login_);
            phost_->ReqUserLogin(&login_, request_id_++);
        }
        else
        {
            std::cout << "认证失败，" << "ErrorID=" << pRspInfo->ErrorID << "  ,ErrMsg=" << pRspInfo->ErrorMsg << std::endl;
        }
    }
 
    virtual void OnRspError(CThostFtdcRspInfoField *pRspInfo, int nRequestID, bool bIsLast) override final
    {
        if (pRspInfo) 
        {
            logger_t::warn("[CTP ERROR] code: {}", pRspInfo->ErrorID);
            logger_t::warn("[CTP ERROR] message: {}", pRspInfo->ErrorMsg);
            logger_t::warn("[CTP ERROR] error order id : {}", nRequestID);
        }
    }

    virtual void OnRspQryDepthMarketData(CThostFtdcDepthMarketDataField *pDepthMarketData, CThostFtdcRspInfoField *pRspInfo, int nRequestID, bool bIsLast) override final
    {
        logger_t::verbose("[CTP]OnRspQryDepthMarketData back");
        if(pDepthMarketData)
        {
            logger_t::verbose("[CTP]OnRspQryDepthMarketData " 
                "back {} {} {} {} {} {} {} {} {} {} {}",bIsLast,
                pDepthMarketData->LastPrice, pDepthMarketData->PreClosePrice,
                pDepthMarketData->OpenPrice, pDepthMarketData->TradingDay,
                pDepthMarketData->InstrumentID,pDepthMarketData->HighestPrice,
                pDepthMarketData->LowestPrice, pDepthMarketData->UpperLimitPrice,
                pDepthMarketData->LowerLimitPrice, pDepthMarketData->Volume);
            auto data = depth_data->add_data();
            data->set_lastprice(pDepthMarketData->LastPrice);
            data->set_precloseprice(pDepthMarketData->PreClosePrice);
            data->set_openprice(pDepthMarketData->OpenPrice);
            data->set_tradingday(pDepthMarketData->TradingDay);
            data->set_contract(pDepthMarketData->InstrumentID);
            data->set_highestprice(pDepthMarketData->HighestPrice);
            data->set_lowestprice(pDepthMarketData->LowestPrice);
            data->set_upperlimitprice(pDepthMarketData->UpperLimitPrice);
            data->set_lowerlimitprice(pDepthMarketData->LowerLimitPrice);
            data->set_openinterest(pDepthMarketData->OpenInterest);
            data->set_volume(pDepthMarketData->Volume);
        }

        if(bIsLast)
        {
            std::shared_ptr<query_result_impt_t> q(new query_result_impt_t);
            q->type = query_result_impt_t::DEPTH;
            q->depth = depth_data;
            q->id = std::to_string(nRequestID);
            OnRtnQueryResult(q);
        }
    }

    virtual void OnRspQryInstrumentCommissionRate(CThostFtdcInstrumentCommissionRateField *pInstrumentCommissionRate, CThostFtdcRspInfoField *pRspInfo, int nRequestID, bool bIsLast)
    {
        logger_t::verbose("[CTP]OnRspQryInstrumentCommissionRate back");
        if(pInstrumentCommissionRate)
        {
            logger_t::verbose("[CTP]OnRspQryInstrumentCommissionRate " 
                "back {} {} {} {} {} {} {} {}",bIsLast,
                pInstrumentCommissionRate->InstrumentID, pInstrumentCommissionRate->OpenRatioByMoney,
                pInstrumentCommissionRate->OpenRatioByVolume, pInstrumentCommissionRate->CloseRatioByMoney,
                pInstrumentCommissionRate->CloseRatioByVolume,pInstrumentCommissionRate->CloseTodayRatioByMoney,
                pInstrumentCommissionRate->CloseTodayRatioByVolume);
            commiss_data->set_openratiobymoney(pInstrumentCommissionRate->OpenRatioByMoney);
            commiss_data->set_openratiobyvolume(pInstrumentCommissionRate->OpenRatioByVolume);
            commiss_data->set_closeratiobymoney(pInstrumentCommissionRate->CloseRatioByMoney);
            commiss_data->set_closeratiobyvolume(pInstrumentCommissionRate->CloseRatioByVolume);
            commiss_data->set_closetodayratiobymoney(pInstrumentCommissionRate->CloseTodayRatioByMoney);
            commiss_data->set_closetodayratiobyvolume(pInstrumentCommissionRate->CloseTodayRatioByVolume);
            commiss_data->set_succeed(true);
        }
        else
        {
            commiss_data->set_succeed(false);
        }

        std::shared_ptr<query_result_impt_t> q(new query_result_impt_t);
        q->type = query_result_impt_t::COMMISS;
        q->commission = commiss_data;
        q->id = std::to_string(nRequestID);
        OnRtnQueryResult(q);
    }

    virtual void OnRspQryInstrument(CThostFtdcInstrumentField *pInstrument, CThostFtdcRspInfoField *pRspInfo, int nRequestID, bool bIsLast) override final
    {
        logger_t::verbose("[CTP]OnRspQryInstrument back");
        if(pInstrument)
        {
            logger_t::verbose("[CTP]OnRspQryInstrument " 
                "back {} {} {} {} {} {} {} {}",bIsLast,
                pInstrument->InstrumentID, pInstrument->OpenDate,
                pInstrument->ExpireDate, pInstrument->StartDelivDate,
                pInstrument->LongMarginRatio,pInstrument->ShortMarginRatio,
                pInstrument->VolumeMultiple, pInstrument->PriceTick);
            auto data = instr_data->add_data();
            data->set_contract(pInstrument->InstrumentID);
            data->set_opendate(pInstrument->OpenDate);
            data->set_expiredate(pInstrument->ExpireDate);
            data->set_startdelivdate(pInstrument->StartDelivDate);
            data->set_longmarginratio(pInstrument->LongMarginRatio);
            data->set_shortmarginratio(pInstrument->ShortMarginRatio);
            data->set_volumemultiple(pInstrument->VolumeMultiple);
            data->set_pricetick(pInstrument->PriceTick);        
        }

        if(bIsLast)
        {
            std::shared_ptr<query_result_impt_t> q(new query_result_impt_t);
            q->type = query_result_impt_t::INSTRU;
            q->instru = instr_data;
            q->id = std::to_string(nRequestID);
            OnRtnQueryResult(q);
        }
    }

    virtual void OnRspQryInvestorPosition(CThostFtdcInvestorPositionField *pInv, CThostFtdcRspInfoField *pRspInfo, int nRequestID, bool bIsLast) 
    {
        //logger_t::verbose("OnRspQryInvestorPosition back {} {}",nRequestID, bIsLast);
        if(pInv)
        {
            int flag = 1;
            if(pInv->PosiDirection == '3')
            {
                flag = -1;
            }
            else  if(pInv->PosiDirection == '1')
            {
                assert(false);
            }
            auto p = position_data->add_info();
            p->set_contract(pInv->InstrumentID);
            p->set_ydposition(flag * pInv->YdPosition);
            p->set_positioncost(pInv->PositionCost);
            p->set_opencost(pInv->OpenCost);
            p->set_todayposition(flag * pInv->TodayPosition);
            p->set_position(flag * pInv->Position);
            p->set_openvolume(flag * pInv->OpenVolume);
            p->set_closevolume(flag * pInv->CloseVolume);
            p->set_openamount(pInv->OpenAmount);
            p->set_closeamount(pInv->CloseAmount);
            p->set_closeprofit(pInv->CloseProfit);
            p->set_positionprofit(pInv->PositionProfit);
            p->set_closeprofitbytrade(pInv->CloseProfitByTrade);
            p->set_closeprofitbydate(pInv->CloseProfitByDate);
            p->set_marginratebymoney(pInv->MarginRateByMoney);
            p->set_marginratebyvolume(pInv->MarginRateByVolume);
            p->set_usemargin(pInv->UseMargin);
            p->set_frozoncapital(pInv->FrozenCash);
            p->set_frozonmargin(pInv->FrozenMargin);
            p->set_frozoncommission(pInv->FrozenCommission);
            p->set_settlementprice(pInv->SettlementPrice);
        }
        else 
        {
            logger_t::info("OnRspQryInvestorPosition returns EMPTY result");
        }

        if(bIsLast)
        {
            std::shared_ptr<query_result_impt_t> q(new query_result_impt_t);
            q->type = query_result_impt_t::POSITION;
            q->position = position_data;
            q->id = std::to_string(nRequestID);
            OnRtnQueryResult(q);
        }        
    }

    virtual void OnRspQryTradingAccount(CThostFtdcTradingAccountField *pTradingAccount, CThostFtdcRspInfoField *pRspInfo, int nRequestID, bool bIsLast)
    {
        logger_t::verbose("OnRspQryTradingAccount back {} {}", nRequestID, bIsLast);
        if(pTradingAccount)
        {
            auto data = customercapital_data->add_info();
            data->set_availablecapital(pTradingAccount->Available);
            data->set_frozoncapital(pTradingAccount->FrozenCash);
            data->set_frozonmargin(pTradingAccount->FrozenMargin);
            data->set_frozoncommission(pTradingAccount->FrozenCommission);
            data->set_marketvalue(pTradingAccount->CurrMargin); // market value为保证金总额
        }
        if(bIsLast)
        {
            std::shared_ptr<query_result_impt_t> q(new query_result_impt_t);
            q->type = query_result_impt_t::CUSTOMERCAPITAL;
            q->customercapital = customercapital_data;
            q->id = std::to_string(nRequestID);
            OnRtnQueryResult(q);
        }        
    }

    virtual void OnRspQryOrder(CThostFtdcOrderField *pOrder, CThostFtdcRspInfoField *pRspInfo, int nRequestID, bool bIsLast)
    {
        logger_t::verbose("OnRspQryOrder back {} {}", nRequestID, bIsLast);
        if(pOrder)
        {
            logger_t::verbose("CThostFtdcOrderField:Contract {} OrderSysId {} OrderStatus {} OrderSubmitStatus {} "
                              "Direction {} Price {} "
                              "VolumeTotalOriginal {} VolumeTotal {} VolumeTraded {} OrderRef {} ExchangeID {}", 
                              pOrder->InstrumentID,pOrder->OrderSysID, pOrder->OrderStatus, pOrder->OrderSubmitStatus,
                              pOrder->Direction, pOrder->LimitPrice,
                              pOrder->VolumeTotalOriginal, pOrder->VolumeTotal, pOrder->VolumeTraded, pOrder->OrderRef, pOrder->ExchangeID);
            auto data = placeorder_data->add_info();
            data->set_contract(pOrder->InstrumentID);
            data->set_target_px(pOrder->LimitPrice);
            signed sign = (pOrder->Direction == THOST_FTDC_D_Buy ? 1 : -1);
            data->set_target_vo(sign * pOrder->VolumeTotalOriginal);
            data->set_filled_volume(sign * pOrder->VolumeTraded);
            data->set_remain_volume(sign * pOrder->VolumeTotal);
            data->set_cancel_volume(sign * (pOrder->VolumeTotalOriginal - pOrder->VolumeTraded - pOrder->VolumeTotal));
            auto num_id = std::stoull(pOrder->OrderRef, NULL, 16);
            data->set_local_id(num_id);
            data->set_exchange_id(pOrder->OrderSysID);

            if (pOrder->OrderSubmitStatus == THOST_FTDC_OSS_Accepted && (pOrder->OrderStatus == THOST_FTDC_OST_PartTradedQueueing || pOrder->OrderStatus == THOST_FTDC_OST_NoTradeQueueing))
            {
                data->set_done(false);
                // only recover mapping for running orders
                id_jys[num_id] = pOrder->ExchangeID;
                id_orderSysId[num_id] = pOrder->OrderSysID;
            }
            else 
            {
                data->set_done(true);
            }
        }
        else 
        {
            logger_t::info("OnRspQryOrder returns EMPTY result");
        }

        if(bIsLast)
        {
            std::shared_ptr<query_result_impt_t> q(new query_result_impt_t);
            q->type = query_result_impt_t::PLACEORDER;
            q->placeorder = placeorder_data;
            q->id = std::to_string(nRequestID);
            OnRtnQueryResult(q);
        }        
    }

private:
    virtual void do_query_action_with_id(query_order_t & query, CThostFtdcTraderApi *api, int id) override final
    {
        if(query.kind() == query_order_t::DEPTH)
        {
            depth_data.reset(new query_depth_result);
            CThostFtdcQryDepthMarketDataField order = {};
            memset(&order, 0, sizeof(order));
            strcpy(order.InstrumentID, query.contract().c_str());
            api->ReqQryDepthMarketData(&order, id);
            depth_data->set_id(std::to_string(id));
        }
        else if(query.kind() == query_order_t::INSTR)
        {
            instr_data.reset(new query_instrument_result);
            CThostFtdcQryInstrumentField order = {};
            strcpy(order.InstrumentID, "");
            strcpy(order.ExchangeID, "");
            strcpy(order.ExchangeInstID, "");
            strcpy(order.ProductID, "");
            api->ReqQryInstrument(&order, id);
        }
        else if(query.kind() == query_order_t::COMMISS)
        {
            commiss_data.reset(new query_commission_result);
            commiss_data->set_contract(query.contract());
            CThostFtdcQryInstrumentCommissionRateField order = {};
            strcpy(order.BrokerID, broker_.c_str());
            strcpy(order.InvestorID, user_.c_str());
            strcpy(order.InstrumentID, query.contract().c_str());
            api->ReqQryInstrumentCommissionRate(&order, id);
        }
        else if(query.kind() == query_order_t::POSITION)
        {
            position_data.reset(new query_position_t);
            CThostFtdcQryInvestorPositionField order = {};
            memset(&order, 0, sizeof(order));
            // strcpy(order.InstrumentID, query.contract().c_str());
            strcpy(order.InvestorID, user_.c_str());
            strcpy(order.BrokerID, broker_.c_str());
            int rslt_code = api->ReqQryInvestorPosition(&order, id);
            if (rslt_code != 0) 
            {
                logger_t::warn("[CTP] queryPosition order with id {} sent failed with error code {}", id, rslt_code);
            }
        }
        else if(query.kind() == query_order_t::CUSTOMERCAPITAL)
        {
            customercapital_data.reset(new query_customercapital_t);
            CThostFtdcQryTradingAccountField order = {};
            memset(&order, 0, sizeof(order));
            strcpy(order.InvestorID, user_.c_str());
            strcpy(order.BrokerID, broker_.c_str());
            int rslt_code = api->ReqQryTradingAccount(&order, id);
            if (rslt_code != 0) {
                logger_t::warn("[CTP] queryCustomerCapital order with id {} sent failed with error code {}", id, rslt_code);
            }
        }
        else if(query.kind() == query_order_t::PLACEORDER)
        {
            placeorder_data.reset(new query_placeorder_t);
            CThostFtdcQryOrderField order = {};
            memset(&order, 0, sizeof(order));
            strcpy(order.InvestorID, user_.c_str());
            strcpy(order.BrokerID, broker_.c_str());
            // strcpy(order.InstrumentID, query.contract().c_str());
            int rslt_code = api->ReqQryOrder(&order, id);
            if (rslt_code != 0) 
            {
                logger_t::warn("[CTP] query order status order with id {} sent failed with error code {}", id, rslt_code);
            }
        }
        else
        {
            // do nothing
        }
    }

    virtual void set_loginreq_field(CThostFtdcReqUserLoginField &login) override final 
    {
        strcpy_s(login.UserProductInfo, "YYKJTRADER");        
    }

    virtual void do_proto2td_action(
            const CThostFtdcRspUserLoginField & rsp,
            const cancel_order_t & from,
            CThostFtdcInputOrderActionField  &to) override final
    {
        std::unique_lock<std::mutex> lock(mutex_);
        auto id = id_jys.find(from.local_id());
        if(id != id_jys.end())
        {
            strcpy(to.ExchangeID, id->second.c_str());
            to.ActionFlag = THOST_FTDC_AF_Delete;
            strcpy(to.OrderSysID, from.exchange_id().c_str());
        }
        else
        {
            for (auto it : id_orderSysId)
            {
                if (it.second==from.exchange_id().c_str())
                {
                    strcpy(to.ExchangeID, (id_jys[it.first]).c_str());
                    to.ActionFlag = THOST_FTDC_AF_Delete;
                    strcpy(to.OrderSysID, from.exchange_id().c_str());
                    return;
                }
            }
            logger_t::warn("No such id {}/{} in this loggin",
                           from.local_id(), from.exchange_id());
        }
    }

    virtual std::string do_proto2td_order(const place_order_t & from, CThostFtdcInputOrderField &to) override final
    {
        strcpy(to.InstrumentID, from.contract().c_str());
        const double ZERO = 0.0;
        to.OrderPriceType = THOST_FTDC_OPT_LimitPrice;
        to.Direction = do_proto2td_direction(from, THOST_FTDC_D_Buy, THOST_FTDC_D_Sell);
        to.CombOffsetFlag[0] = do_proto2td_offsetflag(from, THOST_FTDC_OF_Open, THOST_FTDC_OF_Close, THOST_FTDC_OF_CloseToday, THOST_FTDC_OF_CloseYesterday);
        to.CombHedgeFlag[0] = THOST_FTDC_HF_Speculation;
        to.LimitPrice = from.price();
        to.VolumeTotalOriginal = std::abs(from.volume());
        to.TimeCondition = do_proto2td_timecond(from, THOST_FTDC_TC_IOC, THOST_FTDC_TC_GFD);
        to.VolumeCondition = THOST_FTDC_VC_AV;
        to.MinVolume = ZERO;
        to.ContingentCondition = THOST_FTDC_CC_Immediately;
        to.StopPrice = ZERO;
        to.ForceCloseReason = THOST_FTDC_FCC_NotForceClose;
        to.IsAutoSuspend = 0;
        // algorithm 1
        //uint64_t epoch = ploutus::time::calendar_time_t::local_time().nano_since_epoch() / 1000;
        //uint64_t mod = 1e12;
        //int length = [](uint64_t id){int len = 0; while (id) {id /= 10; len++;} return len;}(time % mod)
        // algorithm 2
        //uint64_t exp_11 = static_cast<uint64_t>(1e11);
        //uint64_t exp_10 = static_cast<uint64_t>(1e10);
        //uint64_t epoch = (ploutus::time::calendar_time_t::local_time().nano_since_epoch() / 10000) % exp_11;
        //epoch = (epoch + 2*exp_10) >= exp_11 ? epoch+2*exp_10 : epoch;
        std::ostringstream oss;
        oss << std::setfill(' ')
            << std::setw(sizeof(TThostFtdcOrderRefType) - 1)
            << id_++;
        strcpy(to.OrderRef, oss.str().c_str());
        return oss.str();
    }

    virtual std::string do_format_exch_id(const std::string & exch_id)
    {
        std::ostringstream oss;
        oss << std::setfill(' ')
            << std::setw(sizeof(TThostFtdcOrderRefType) - 1)
            << exch_id;
        return oss.str();
    }

    virtual std::string do_get_exch_order_id(const CThostFtdcOrderField & order) override final
    {
        return order.OrderSysID;
    }

    virtual std::string do_get_td_place_id(const CThostFtdcInputOrderField & order) override final
    {
        return order.OrderRef;
    }

    virtual std::string do_get_td_trade_id(const CThostFtdcTradeField & trade) override final
    {
        return trade.OrderRef;
    }

    virtual std::string do_get_td_order_id(const CThostFtdcOrderField & order) override final
    {
        return order.OrderRef;
    }

    virtual bool do_td2proto_result(const CThostFtdcInputOrderField & order, const CThostFtdcRspInfoField & resp, order_result_t & result) override final
    {
        /*
        if(resp.ErrorID != 0)
        {
            result.set_cancel(result.remain_volume());
            result.set_cancel_volume(result.remain_volume());
            result.set_remain_volume(0);
        }
        */
        logger_t::verbose(
                "Receive place_order response:"
                "CThostFtdcRspInfoField("
                "{} {} {} {} {} {} {} {} {} {}" 
                "{} {} {} {} {} {} {} {} {} {}" 
                "{} {} {}) " 
                "& CThostFtdcRspInfoField({} {}).",
                order.BrokerID,
                order.InvestorID,
                order.InstrumentID,
                order.OrderRef,
                order.UserID,
                order.OrderPriceType,
                order.Direction,
                order.CombOffsetFlag[0],
                order.CombHedgeFlag[0],
                order.LimitPrice,
                order.VolumeTotalOriginal,
                order.TimeCondition,
                order.GTDDate,
                order.VolumeCondition,
                order.MinVolume,
                order.ContingentCondition,
                order.StopPrice,
                order.ForceCloseReason,
                order.IsAutoSuspend,
                order.BusinessUnit,
                order.RequestID,
                order.UserForceClose,
                order.IsSwapOrder,
                resp.ErrorID,
                resp.ErrorMsg);
        return true;
    }

    virtual bool do_td2proto_result(const CThostFtdcTradeField& trade, order_result_t& result) override final
    {
        logger_t::verbose(
                "Receive trade_result response:"
                "CThostFtdcTradeField("
                "{} {} {} {} {} {} {} {} {} {}" 
                "{} {} {} {} {} {} {} {} {} {}" 
                "{} {}) ",
                trade.ExchangeID,
                trade.TradeID,
                trade.Direction,
                trade.OrderSysID,
                trade.ParticipantID,
                trade.ClientID,
                trade.TradingRole,
                trade.ExchangeInstID,
                trade.OffsetFlag,
                trade.HedgeFlag,
                trade.Price,
                trade.Volume,
                trade.TradeDate,
                trade.TradeTime,
                trade.TradeType,
                trade.PriceSource,
                trade.TraderID,
                trade.OrderLocalID,
                trade.ClearingPartID,
                trade.BusinessUnit,
                trade.SequenceNo,
                trade.TradeSource);
        int64_t current = trade.Direction == THOST_FTDC_D_Buy ? trade.Volume : -trade.Volume;
        result.set_price(trade.Price);
        result.set_volume(current);
        result.set_filled_volume(result.filled_volume()+current);
        result.set_remain_volume(result.remain_volume()-current);
        result.set_status(order_result_t::PARTIAL);
        if(result.remain_volume() != 0)
        {
            return true;
        }

        result.set_done(true);
        if (result.filled_volume() == 0)
        {
            result.set_status(order_result_t::CANCEL);
        }
        else if (result.cancel_volume() == 0)
        {
            result.set_status(order_result_t::FILLED);
        }
        else
        {
            result.set_status(order_result_t::PARTIAL);
        }
        return true;
    }

    virtual void get_result_from_td(const CThostFtdcOrderField& order, order_result_t& result) override final
    {
        logger_t::verbose("CThostFtdcOrderField:Contract {} OrderSysId {} OrderStatus {} OrderSubmitStatus {} VolumeTotalOriginal {} VolumeTraded {} VolumeTotal {} OrderRef {} ExchangeID {}",
                          order.InstrumentID,order.OrderSysID, order.OrderStatus, order.OrderSubmitStatus, order.VolumeTotalOriginal , order.VolumeTraded, order.VolumeTotal, order.OrderRef, order.ExchangeID);
        
        result.set_local_id(std::stoull(order.OrderRef, NULL, 16));
        result.set_exchange_id(order.OrderSysID);
        result.set_contract(order.InstrumentID);
        signed sign = order.Direction == THOST_FTDC_D_Buy ? 1 : -1;
        result.set_target_vo(sign * order.VolumeTotalOriginal);
        result.set_target_px(order.LimitPrice);
        result.set_filled_volume(sign * order.VolumeTraded);
        result.set_remain_volume(sign * order.VolumeTotal);
        result.set_cancel_volume(sign * (order.VolumeTotalOriginal - order.VolumeTraded - order.VolumeTotal));

        if (order.OrderSubmitStatus == THOST_FTDC_OSS_Accepted && (order.OrderStatus == THOST_FTDC_OST_PartTradedQueueing || order.OrderStatus == THOST_FTDC_OST_NoTradeQueueing))
        {
            result.set_done(false);
        }
        else 
        {
            result.set_done(true);
        }
        logger_t::verbose("[ctp_td2proto_result] rebuild order_result {}/{}",
                          result.local_id(), result.exchange_id());
    }

    virtual bool do_td2proto_result(const CThostFtdcOrderField & order, order_result_t & result) override final
    {
        logger_t::verbose("CThostFtdcOrderField:Contract {} OrderSysId {} OrderStatus {} OrderSubmitStatus {} VolumeTotalOriginal {} VolumeTraded {} VolumeTotal {} OrderRef {} ExchangeID {}", 
            order.InstrumentID,order.OrderSysID, order.OrderStatus, order.OrderSubmitStatus, order.VolumeTotalOriginal , order.VolumeTraded, order.VolumeTotal, order.OrderRef, order.ExchangeID);
        
        if (order.OrderSubmitStatus == THOST_FTDC_OSS_InsertSubmitted)
        {
            if(order.OrderStatus == THOST_FTDC_OST_Unknown)
            {
                return false;
            }
            else if ( order.OrderStatus == THOST_FTDC_OST_Canceled)
            {
                signed sign = order.Direction == THOST_FTDC_D_Buy ? 1 : -1;
                result.set_status(order_result_t::CANCEL);
                result.set_cancel(order.VolumeTotal * sign);
                result.set_cancel_volume(order.VolumeTotal * sign);
                result.set_remain_volume(0);
                result.set_done(true);
                return true;
            }
        }
        else if (order.OrderSubmitStatus == THOST_FTDC_OSS_InsertRejected)
        {
            result.set_cancel(result.remain_volume());
            result.set_cancel_volume(result.remain_volume());
            result.set_remain_volume(0);
            result.set_status(order_result_t::REJECT);
            result.set_done(true);
            return true;
        }
        else if (order.OrderSubmitStatus == THOST_FTDC_OSS_CancelRejected)
        {
            return false;
        }
        else if(order.OrderSubmitStatus == THOST_FTDC_OSS_Accepted)
        {
            signed sign = order.Direction == THOST_FTDC_D_Buy ? 1 : -1;
            if (order.OrderStatus == THOST_FTDC_OST_Canceled)
            {
                if (order.VolumeTraded == 0)
                {
                    result.set_status(order_result_t::CANCEL);
                    result.set_cancel(order.VolumeTotal * sign);
                    result.set_cancel_volume(order.VolumeTotal * sign);
                    result.set_remain_volume(0);
                    result.set_done(true);
                    return true;
                }
                else
                {
                    result.set_cancel(order.VolumeTotal * sign);
                    result.set_cancel_volume(result.cancel_volume() + result.cancel());
                    result.set_remain_volume(result.remain_volume() - result.cancel());
                    if(result.remain_volume() == 0)
                    {
                        result.set_done(true);
                        result.set_status(order_result_t::CANCEL);
                    }
                    return true;
                }
            }
            else if(order.OrderStatus == THOST_FTDC_OST_PartTradedNotQueueing)
            {
                result.set_remain_volume(order.VolumeTraded * sign);
                result.set_cancel_volume(order.VolumeTotal * sign);
                result.set_cancel(order.VolumeTotal * sign);
                return true;
            }
            else if(order.OrderStatus == THOST_FTDC_OST_NoTradeNotQueueing)
            {
                result.set_status(order_result_t::CANCEL);
                result.set_cancel(order.VolumeTotal * sign);
                result.set_cancel_volume(order.VolumeTotal * sign);
                result.set_remain_volume(0);
                result.set_done(true);
                return true;

            }
        }
        if (result.exchange_id().length() == 0)
        {
            if(strlen(order.OrderSysID) != 0)
            {
                std::unique_lock<std::mutex> lock(mutex_);
                id_jys[result.local_id()] = std::string(order.ExchangeID);
                result.set_status(order_result_t::ACCEPT);
                result.set_exchange_id(order.OrderSysID);
                return true;
            }
        }
        return false;
    }

    exchange_imp_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password, CThostFtdcTraderApi *phost)
        : _imp_t(ip, broker.substr(0,3) == "rh_" ? broker.substr(3) : broker, user, password, THOST_TERT_QUICK, phost, false),
          phost_(phost), broker_(broker.substr(0,3) == "rh_" ? broker.substr(3) : broker), user_(user)
    {
        request_id_ = 0;
        strcpy_s(login_.BrokerID, broker_.c_str());
        strcpy_s(login_.UserID, user.c_str());
        strcpy_s(login_.Password, password.c_str());
        strcpy_s(login_.InterfaceProductInfo, "zytz2020");
    }

    virtual void OnRspUserLogin(CThostFtdcRspUserLoginField *pRspUserLogin, CThostFtdcRspInfoField *pRspInfo, int nRequestID, bool bIsLast) override final
    {
        if (!pRspInfo->ErrorID)
        {
            CThostFtdcSettlementInfoConfirmField req;
            memset(&req, 0, sizeof(req));
            strcpy(req.BrokerID, pRspUserLogin->BrokerID);
            strcpy(req.InvestorID, pRspUserLogin->UserID);
            phost_->ReqSettlementInfoConfirm(&req, nRequestID);
        }
        id_ = atoi(pRspUserLogin->MaxOrderRef);
        logger_t::verbose("OnRspUserLogin MaxOrderRef: {}", id_);
        _imp_t::OnRspUserLogin(pRspUserLogin, pRspInfo, nRequestID, bIsLast);
    }

private:
    std::atomic<uint8_t> request_id_;
    std::atomic<uint64_t> id_;
    CThostFtdcReqUserLoginField login_ = {};
    std::shared_ptr<query_depth_result> depth_data;
    std::shared_ptr<query_instrument_result> instr_data;
    std::shared_ptr<query_commission_result> commiss_data;
    std::shared_ptr<query_position_t> position_data;  
    std::shared_ptr<query_customercapital_t> customercapital_data;  
    std::shared_ptr<query_placeorder_t> placeorder_data;  
    CThostFtdcTraderApi *phost_;
    std::mutex mutex_;
    std::unordered_map<int, std::string> id_jys;
    std::unordered_map<int, std::string> id_orderSysId;
    std::string broker_;
    std::string user_;
    std::string appid_;
    std::string authcode_;
};

void td_exchange_t::send(msg_t& req, std::shared_ptr<receptor_i> recptor)
{
    return impl_->send(req, recptor);
}

td_exchange_t::td_exchange_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password)
    : impl_(new exchange_imp_t(ip, broker, user, password))
{
    impl_->run();
}

td_exchange_t::td_exchange_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password, const std::string& appid, const std::string& authcode)
    : impl_(new exchange_imp_t(ip, broker, user, password, appid, authcode))
{
    impl_->run();
}

td_exchange_t::~td_exchange_t()
{
}

