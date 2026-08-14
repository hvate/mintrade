/*
 * 2026 Hvate
 * All rights reserved.
 */

#include "td_exchange_t.h"
#include "ThostFtdcTraderApi.h"
#include "ploutus/exchange/ftdc/td_exchange_imp_t.h"

#include <map>

using namespace ctp;
using namespace ploutus::exchange::ftdc;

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
} // namespace

class td_exchange_t::exchange_imp_t : private _imp_t
{
    private:
        CThostFtdcTraderApi* createTraderApi()
        {
            return CThostFtdcTraderApi::CreateFtdcTraderApi();
        }

    public:
        exchange_imp_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password)
          : exchange_imp_t(ip, broker, user, password, CThostFtdcTraderApi::CreateFtdcTraderApi())
        {
        }

        exchange_imp_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password, const std::string& appid, const std::string& authcode)
          : exchange_imp_t(ip, broker, user, password, createTraderApi())
        {
                appid_ = appid;
                authcode_ = authcode;
        }

        using _imp_t::run;
        using _imp_t::send;

        virtual bool needs_authenticate() const override { return !appid_.empty(); }

        virtual int do_authenticate() override
        {
            PLOUTUS_LOGI("Authentication starting");
            static const char* version = phost_->GetApiVersion();
            PLOUTUS_LOGI("CTP API version: {}", version);

            CThostFtdcReqAuthenticateField field;
            memset(&field, 0, sizeof(field));
            strcpy_s(field.BrokerID, login_.BrokerID);
            strcpy_s(field.UserID, login_.UserID);
            strcpy_s(field.UserProductInfo, "YYKJTRADER");
            strcpy_s(field.AppID, appid_.c_str());
            strcpy_s(field.AuthCode, authcode_.c_str());
            PLOUTUS_LOGI("Authentication started");
            return phost_->ReqAuthenticate(&field, 10000);
        }

        void OnRspAuthenticate(CThostFtdcRspAuthenticateField* pRspAuthenticateField, CThostFtdcRspInfoField* pRspInfo, int nRequestID, bool bIsLast)
        {
            PLOUTUS_LOGI("OnRspAuthenticate");
            if (pRspInfo != NULL && pRspInfo->ErrorID == 0)
            {
                PLOUTUS_LOGI("Authentication succeed");
                set_loginreq_field(login_);
                phost_->ReqUserLogin(&login_, next_request_id());
            }
            else
            {
                PLOUTUS_LOGE("Authentication failed, ErrorID={}", pRspInfo ? pRspInfo->ErrorID : -1);
                complete_login_attempt(false);
            }
        }

        virtual void OnFrontDisconnected(int nReason) override final
        {
            PLOUTUS_LOGW("CTP Server disconnected - login (broker & user): {} & {} - reason: {}", login_.BrokerID, login_.UserID, nReason);
        }

        virtual void OnHeartBeatWarning(int nTimeLapse) override final
        {
            PLOUTUS_LOGW("CTP heartbeat out of time - login (broker & user): {} & {} - TimeLapse: {}", login_.BrokerID, login_.UserID, nTimeLapse);
        }

        virtual void OnRspError(CThostFtdcRspInfoField* pRspInfo, int nRequestID, bool bIsLast) override final
        {
            if (pRspInfo && pRspInfo->ErrorID != 0)
            {
                PLOUTUS_LOGW("[CTP ERROR] code: {}, message: {}, error order id: {}", pRspInfo->ErrorID, pRspInfo->ErrorMsg, nRequestID);
            }

            if (bIsLast)
            {
                fail_query_rsp(nRequestID, pRspInfo ? pRspInfo->ErrorID : -1);
            }
        }

        virtual void OnRspQryDepthMarketData(CThostFtdcDepthMarketDataField* pDepthMarketData, CThostFtdcRspInfoField* pRspInfo, int nRequestID, bool bIsLast) override final
        {
            PLOUTUS_LOGD("OnRspQryDepthMarketData back");
            auto depth_data = find_pending_depth(nRequestID);
            if (!depth_data)
            {
                PLOUTUS_LOGW("QryDepthMarketData unknown request_id={}", nRequestID);
                if (bIsLast && pRspInfo && pRspInfo->ErrorID != 0)
                {
                    fail_query_rsp(nRequestID, pRspInfo->ErrorID);
                }
                return;
            }

            if(pDepthMarketData)
            {
                PLOUTUS_LOGD("[CTP]OnRspQryDepthMarketData back {} {} {} {} {} {} {} {} {} {} {}", bIsLast,
                    pDepthMarketData->LastPrice, pDepthMarketData->PreClosePrice,
                    pDepthMarketData->OpenPrice, pDepthMarketData->TradingDay, pDepthMarketData->InstrumentID,pDepthMarketData->HighestPrice,
                    pDepthMarketData->LowestPrice, pDepthMarketData->UpperLimitPrice, pDepthMarketData->LowerLimitPrice, pDepthMarketData->Volume);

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
                depth_data = take_pending_depth(nRequestID);
                if (pRspInfo && pRspInfo->ErrorID != 0)
                {
                    PLOUTUS_LOGW("[CTP] QryDepthMarketData ErrorID={} {}", pRspInfo->ErrorID, pRspInfo->ErrorMsg);
                    fail_query_rsp(nRequestID, pRspInfo->ErrorID);
                    return;
                }

                std::shared_ptr<query_result_impt_t> q(new query_result_impt_t);
                q->depth = depth_data;
                q->id = std::to_string(nRequestID);
                q->type = query_result_impt_t::DEPTH;
                OnRtnQueryResult(q);
            }
        }

        virtual void OnRspQryInstrumentCommissionRate(CThostFtdcInstrumentCommissionRateField* pInstrumentCommissionRate, CThostFtdcRspInfoField* pRspInfo, int nRequestID, bool bIsLast)
        {
            PLOUTUS_LOGD("[CTP]OnRspQryInstrumentCommissionRate back");
            auto commiss_data = find_pending_commiss(nRequestID);
            if (!commiss_data)
            {
                PLOUTUS_LOGW("[CTP] QryInstrumentCommissionRate unknown request_id={}", nRequestID);
                if (bIsLast && pRspInfo && pRspInfo->ErrorID != 0)
                    fail_query_rsp(nRequestID, pRspInfo->ErrorID);
                return;
            }

            if(pInstrumentCommissionRate)
            {
                commiss_data->set_succeed(true);
                commiss_data->set_openratiobymoney(pInstrumentCommissionRate->OpenRatioByMoney);
                commiss_data->set_openratiobyvolume(pInstrumentCommissionRate->OpenRatioByVolume);
                commiss_data->set_closeratiobymoney(pInstrumentCommissionRate->CloseRatioByMoney);
                commiss_data->set_closeratiobyvolume(pInstrumentCommissionRate->CloseRatioByVolume);
                commiss_data->set_closetodayratiobymoney(pInstrumentCommissionRate->CloseTodayRatioByMoney);
                commiss_data->set_closetodayratiobyvolume(pInstrumentCommissionRate->CloseTodayRatioByVolume);
            }

            if (!bIsLast)
                return;

            commiss_data = take_pending_commiss(nRequestID);
            if (pRspInfo && pRspInfo->ErrorID != 0)
            {
                commiss_data->set_succeed(false);
                PLOUTUS_LOGW("[CTP] QryInstrumentCommissionRate ErrorID={} {}", pRspInfo->ErrorID, pRspInfo->ErrorMsg);
            }

            std::shared_ptr<query_result_impt_t> q(new query_result_impt_t);
            q->commission = commiss_data;
            q->id = std::to_string(nRequestID);
            q->type = query_result_impt_t::COMMISS;
            OnRtnQueryResult(q);
        }

        virtual void OnRspQryInstrument(CThostFtdcInstrumentField* pInstrument, CThostFtdcRspInfoField* pRspInfo, int nRequestID, bool bIsLast) override final
        {
            PLOUTUS_LOGD("[CTP]OnRspQryInstrument back");
            auto instr_data = find_pending_instr(nRequestID);
            if (!instr_data)
            {
                PLOUTUS_LOGW("[CTP] QryInstrument unknown request_id={}", nRequestID);
                if (bIsLast && pRspInfo && pRspInfo->ErrorID != 0)
                    fail_query_rsp(nRequestID, pRspInfo->ErrorID);
                return;
            }

            if(pInstrument)
            {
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
                instr_data = take_pending_instr(nRequestID);
                if (pRspInfo && pRspInfo->ErrorID != 0)
                {
                    PLOUTUS_LOGW("[CTP] QryInstrument ErrorID={} {}", pRspInfo->ErrorID, pRspInfo->ErrorMsg);
                    fail_query_rsp(nRequestID, pRspInfo->ErrorID);
                    return;
                }

                std::shared_ptr<query_result_impt_t> q(new query_result_impt_t);
                q->instru = instr_data;
                q->id = std::to_string(nRequestID);
                q->type = query_result_impt_t::INSTRU;
                OnRtnQueryResult(q);
            }
        }

        virtual void OnRspQryInvestorPosition(CThostFtdcInvestorPositionField* pInv, CThostFtdcRspInfoField* pRspInfo, int nRequestID, bool bIsLast) 
        {
            auto position_data = find_pending_position(nRequestID);
            if (!position_data)
            {
                PLOUTUS_LOGW("[CTP] QryInvestorPosition unknown request_id={}", nRequestID);
                if (bIsLast && pRspInfo && pRspInfo->ErrorID != 0)
                    fail_query_rsp(nRequestID, pRspInfo->ErrorID);
                return;
            }

            if(pInv && !(pInv->YdPosition == 0 && pInv->TodayPosition == 0 && pInv->Position == 0))
            {
                int flag = 1;
                if (pInv->PosiDirection == THOST_FTDC_PD_Short)
                {
                    flag = -1;
                }
                else if ((pInv->PosiDirection == THOST_FTDC_PD_Long) || (pInv->PosiDirection == THOST_FTDC_PD_Net))
                {
                    flag = 1;
                }
                else
                {
                    PLOUTUS_LOGW("[CTP] unknown PosiDirection={} contract={}", pInv->PosiDirection, pInv->InstrumentID);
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

            if (!bIsLast)
                return;

            position_data = take_pending_position(nRequestID);
            if (pRspInfo && pRspInfo->ErrorID != 0)
            {
                PLOUTUS_LOGW("[CTP] QryInvestorPosition ErrorID={} {}", pRspInfo->ErrorID, pRspInfo->ErrorMsg);
                fail_query_rsp(nRequestID, pRspInfo->ErrorID);
                return;
            }

            position_data->set_succeed(true);
            std::shared_ptr<query_result_impt_t> q(new query_result_impt_t);
            q->type = query_result_impt_t::POSITION;
            q->position = position_data;
            q->id = std::to_string(nRequestID);
            OnRtnQueryResult(q);
        }

        virtual void OnRspQryTradingAccount(CThostFtdcTradingAccountField* pTradingAccount, CThostFtdcRspInfoField* pRspInfo, int nRequestID, bool bIsLast)
        {
            PLOUTUS_LOGD("OnRspQryTradingAccount back {} {}", nRequestID, bIsLast);
            auto customercapital_data = find_pending_customercapital(nRequestID);
            if (!customercapital_data)
            {
                PLOUTUS_LOGW("[CTP] QryTradingAccount unknown request_id={}", nRequestID);
                if (bIsLast && pRspInfo && pRspInfo->ErrorID != 0)
                    fail_query_rsp(nRequestID, pRspInfo->ErrorID);
                return;
            }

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
                customercapital_data = take_pending_customercapital(nRequestID);
                if (pRspInfo && pRspInfo->ErrorID != 0)
                {
                    PLOUTUS_LOGW("[CTP] QryTradingAccount ErrorID={} {}", pRspInfo->ErrorID, pRspInfo->ErrorMsg);
                    fail_query_rsp(nRequestID, pRspInfo->ErrorID);
                    return;
                }

                customercapital_data->set_succeed(true);
                std::shared_ptr<query_result_impt_t> q(new query_result_impt_t);
                q->type = query_result_impt_t::CUSTOMERCAPITAL;
                q->customercapital = customercapital_data;
                q->id = std::to_string(nRequestID);
                OnRtnQueryResult(q);
            }        
        }

        virtual void OnRspQryOrder(CThostFtdcOrderField* pOrder, CThostFtdcRspInfoField* pRspInfo, int nRequestID, bool bIsLast)
        {
            PLOUTUS_LOGD("OnRspQryOrder back {} {}", nRequestID, bIsLast);
            auto placeorder_data = find_pending_placeorder(nRequestID);
            if (!placeorder_data)
            {
                PLOUTUS_LOGW("[CTP] QryOrder unknown request_id={}", nRequestID);
                if (bIsLast && pRspInfo && pRspInfo->ErrorID != 0)
                {
                    fail_query_rsp(nRequestID, pRspInfo->ErrorID);
                }
                return;
            }

            if(pOrder)
            {
                PLOUTUS_LOGD("CThostFtdcOrderField:Contract {} OrderSysId {} OrderStatus {} OrderSubmitStatus " 
                    "{} Direction {} Price {} VolumeTotalOriginal {} VolumeTotal {} VolumeTraded {} OrderRef {} ExchangeID {}", 
                    pOrder->InstrumentID,pOrder->OrderSysID, pOrder->OrderStatus, pOrder->OrderSubmitStatus, pOrder->Direction, 
                    pOrder->LimitPrice, pOrder->VolumeTotalOriginal, pOrder->VolumeTotal, pOrder->VolumeTraded, pOrder->OrderRef, pOrder->ExchangeID);

                auto data = placeorder_data->add_info();
                data->set_contract(pOrder->InstrumentID);
                data->set_target_px(pOrder->LimitPrice);
                signed sign = (pOrder->Direction == THOST_FTDC_D_Buy ? 1 : -1);
                data->set_target_vo(sign * pOrder->VolumeTotalOriginal);
                data->set_filled_volume(sign * pOrder->VolumeTraded);
                data->set_remain_volume(sign * pOrder->VolumeTotal);
                data->set_cancel_volume(sign * (pOrder->VolumeTotalOriginal - pOrder->VolumeTraded - pOrder->VolumeTotal));
                auto num_id = parse_order_ref_id(pOrder->OrderRef);
                data->set_local_id(num_id);
                data->set_exchange_id(pOrder->OrderSysID);

                if (pOrder->OrderSubmitStatus == THOST_FTDC_OSS_Accepted && (pOrder->OrderStatus == THOST_FTDC_OST_PartTradedQueueing || pOrder->OrderStatus == THOST_FTDC_OST_NoTradeQueueing))
                {
                    data->set_done(false);
                    // only recover mapping for running orders
                    std::unique_lock<std::mutex> lock(mutex_);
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
                PLOUTUS_LOGI("OnRspQryOrder returns EMPTY result");
            }

            if(bIsLast)
            {
                placeorder_data = take_pending_placeorder(nRequestID);
                if (pRspInfo && pRspInfo->ErrorID != 0)
                {
                    PLOUTUS_LOGW("[CTP] QryOrder ErrorID={} {}", pRspInfo->ErrorID, pRspInfo->ErrorMsg);
                    fail_query_rsp(nRequestID, pRspInfo->ErrorID);
                    return;
                }

                std::shared_ptr<query_result_impt_t> q(new query_result_impt_t);
                q->type = query_result_impt_t::PLACEORDER;
                q->placeorder = placeorder_data;
                q->id = std::to_string(nRequestID);
                OnRtnQueryResult(q);
            }        
        }

    private:
        virtual int do_query_action_with_id(query_order_t& query, CThostFtdcTraderApi* api, int id) override final
        {
            if(query.kind() == query_order_t::DEPTH)
            {
                auto buf = std::make_shared<query_depth_result>();
                buf->set_id(std::to_string(id));
                put_pending_depth(id, buf);
                CThostFtdcQryDepthMarketDataField order = {};
                memset(&order, 0, sizeof(order));
                strcpy_s(order.InstrumentID, query.contract().c_str());
                return api->ReqQryDepthMarketData(&order, id);
            }

            if(query.kind() == query_order_t::INSTR)
            {
                put_pending_instr(id, std::make_shared<query_instrument_result>());
                CThostFtdcQryInstrumentField order = {};
                strcpy_s(order.InstrumentID, "");
                strcpy_s(order.ExchangeID, "");
                strcpy_s(order.ExchangeInstID, "");
                strcpy_s(order.ProductID, "");
                return api->ReqQryInstrument(&order, id);
            }

            if(query.kind() == query_order_t::COMMISS)
            {
                auto buf = std::make_shared<query_commission_result>();
                buf->set_contract(query.contract());
                put_pending_commiss(id, buf);
                CThostFtdcQryInstrumentCommissionRateField order = {};
                strcpy_s(order.BrokerID, broker_.c_str());
                strcpy_s(order.InvestorID, user_.c_str());
                strcpy_s(order.InstrumentID, query.contract().c_str());
                return api->ReqQryInstrumentCommissionRate(&order, id);
            }

            if(query.kind() == query_order_t::POSITION)
            {
                put_pending_position(id, std::make_shared<query_position_t>());
                CThostFtdcQryInvestorPositionField order = {};
                memset(&order, 0, sizeof(order));
                strcpy_s(order.InvestorID, user_.c_str());
                strcpy_s(order.BrokerID, broker_.c_str());
                return api->ReqQryInvestorPosition(&order, id);
            }

            if(query.kind() == query_order_t::CUSTOMERCAPITAL)
            {
                put_pending_customercapital(id, std::make_shared<query_customercapital_t>());
                CThostFtdcQryTradingAccountField order = {};
                memset(&order, 0, sizeof(order));
                strcpy_s(order.InvestorID, user_.c_str());
                strcpy_s(order.BrokerID, broker_.c_str());
                return api->ReqQryTradingAccount(&order, id);
            }

            if(query.kind() == query_order_t::PLACEORDER)
            {
                put_pending_placeorder(id, std::make_shared<query_placeorder_t>());
                CThostFtdcQryOrderField order = {};
                memset(&order, 0, sizeof(order));
                strcpy_s(order.InvestorID, user_.c_str());
                strcpy_s(order.BrokerID, broker_.c_str());
                return api->ReqQryOrder(&order, id);
            }

            PLOUTUS_LOGW("[CTP] unsupported query kind {} id {}", static_cast<int>(query.kind()), id);
            return -1;
        }

        virtual void clear_pending_query_context(int request_id) override
        {
            erase_pending_query(request_id);
        }

        virtual void set_loginreq_field(CThostFtdcReqUserLoginField& login) override final 
        {
            strcpy_s(login.UserProductInfo, "YYKJTRADER");
            strcpy_s(login.InterfaceProductInfo, "zytz2020");
        }

        virtual void do_proto2td_action(const CThostFtdcRspUserLoginField& rsp, const cancel_order_t& from, CThostFtdcInputOrderActionField& to) override final
        {
            std::unique_lock<std::mutex> lock(mutex_);
            auto id = id_jys.find(from.local_id());
            if(id != id_jys.end())
            {
                strcpy_s(to.ExchangeID, id->second.c_str());
                to.ActionFlag = THOST_FTDC_AF_Delete;
                strcpy_s(to.OrderSysID, from.exchange_id().c_str());
            }
            else
            {
                for (auto it : id_orderSysId)
                {
                    if (it.second == from.exchange_id())
                    {
                        strcpy_s(to.ExchangeID, (id_jys[it.first]).c_str());
                        to.ActionFlag = THOST_FTDC_AF_Delete;
                        strcpy_s(to.OrderSysID, from.exchange_id().c_str());
                        return;
                    }
                }

                PLOUTUS_LOGW("No such id {}/{} in this loggin", from.local_id(), from.exchange_id());
            }
        }

        virtual std::string do_proto2td_order(const place_order_t& from, CThostFtdcInputOrderField& to) override final
        {
            const double ZERO = 0.0;
            strcpy_s(to.InstrumentID, from.contract().c_str());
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

            //TODO
            std::ostringstream oss;
            oss << std::setfill(' ')
                << std::setw(sizeof(TThostFtdcOrderRefType) - 1)
                << id_++;
            strcpy_s(to.OrderRef, oss.str().c_str());
            return oss.str();
        }

        virtual std::string do_format_exch_id(const std::string& exch_id)
        {
            //TODO
            std::ostringstream oss;
            oss << std::setfill(' ')
                << std::setw(sizeof(TThostFtdcOrderRefType) - 1)
                << exch_id;
            return oss.str();
        }

        virtual std::string do_get_exch_order_id(const CThostFtdcOrderField& order) override final
        {
            return order.OrderSysID;
        }

        virtual std::string do_get_td_place_id(const CThostFtdcInputOrderField& order) override final
        {
            return order.OrderRef;
        }

        virtual std::string do_get_td_trade_id(const CThostFtdcTradeField& trade) override final
        {
            return trade.OrderRef;
        }

        virtual std::string do_get_td_order_id(const CThostFtdcOrderField& order) override final
        {
            return order.OrderRef;
        }

        virtual bool do_td2proto_result(const CThostFtdcInputOrderField& order, const CThostFtdcRspInfoField& resp, order_result_t& result) override final
        {
            // PLACE 仅 OnRspOrderInsert。成功 Rsp 在 SimNow 常缺席。
            // true → handle 推 ORD_STS（ErrorID!=0 时 base 已设 REJECT）；false → 不推。
            // 真正 ACCEPT 只来自 ORDER + 非空 OrderSysID，避免成功 PLACE 再推一次空 exchange_id。
            PLOUTUS_LOGD("Receive place_order response: CThostFtdcRspInfoField({} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {}" 
                "{} {} {}) & CThostFtdcRspInfoField(ErrorID={}).",
                order.BrokerID, order.InvestorID, order.InstrumentID, order.OrderRef, order.UserID, order.OrderPriceType, order.Direction, 
                order.CombOffsetFlag[0], order.CombHedgeFlag[0], order.LimitPrice, order.VolumeTotalOriginal, order.TimeCondition, 
                order.GTDDate, order.VolumeCondition, order.MinVolume, order.ContingentCondition, order.StopPrice, order.ForceCloseReason, 
                order.IsAutoSuspend, order.BusinessUnit, order.RequestID, order.UserForceClose, order.IsSwapOrder, resp.ErrorID);
            return resp.ErrorID != 0;  // 拒单推 REJECT；成功静默
        }

        virtual bool do_td2proto_result(const CThostFtdcTradeField& trade, order_result_t& result) override final
        {
            PLOUTUS_LOGD("Receive trade_result response: CThostFtdcTradeField({} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {}) ",
                trade.ExchangeID, trade.TradeID, trade.Direction, trade.OrderSysID, trade.ParticipantID, trade.ClientID, trade.TradingRole,
                trade.ExchangeInstID, trade.OffsetFlag, trade.HedgeFlag, trade.Price, trade.Volume, trade.TradeDate, trade.TradeTime, trade.TradeType,
                trade.PriceSource, trade.TraderID, trade.OrderLocalID, trade.ClearingPartID, trade.BusinessUnit, trade.SequenceNo, trade.TradeSource);

            int64_t current = trade.Direction == THOST_FTDC_D_Buy ? trade.Volume : -trade.Volume;
            result.set_volume(current);
            result.set_price(trade.Price);
            result.set_status(order_result_t::PARTIAL);
            result.set_filled_volume(result.filled_volume() + current);
            result.set_remain_volume(result.remain_volume() - current);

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
            PLOUTUS_LOGD("CThostFtdcOrderField:Contract {} OrderSysId {} OrderStatus {} OrderSubmitStatus {} VolumeTotalOriginal {} VolumeTraded {} VolumeTotal {} OrderRef {} ExchangeID {}",
                              order.InstrumentID,order.OrderSysID, order.OrderStatus, order.OrderSubmitStatus, order.VolumeTotalOriginal , order.VolumeTraded, order.VolumeTotal, order.OrderRef, order.ExchangeID);
        
            result.set_local_id(parse_order_ref_id(order.OrderRef));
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

            PLOUTUS_LOGD("[ctp_td2proto_result] rebuild order_result {}/{}", result.local_id(), result.exchange_id());
        }

        virtual bool do_td2proto_result(const CThostFtdcOrderField& order, order_result_t& result) override final
        {
            PLOUTUS_LOGD("CThostFtdcOrderField:Contract {} OrderSysId {} OrderStatus {} OrderSubmitStatus {} VolumeTotalOriginal {} VolumeTraded {} VolumeTotal {} OrderRef {} ExchangeID {}", 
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
                    // P0：不在队列的部成。remain 不得写成成交量；撤余收口 done。
                    // VolumeTotal 为未排队余量；柜台给 0 时回退 orig-traded。
                    const int cancel_abs = (order.VolumeTotal != 0)
                        ? order.VolumeTotal
                        : (order.VolumeTotalOriginal - order.VolumeTraded);
                    result.set_filled_volume(sign * order.VolumeTraded);
                    result.set_cancel(sign * cancel_abs);
                    result.set_cancel_volume(sign * cancel_abs);
                    result.set_remain_volume(0);
                    result.set_done(true);
                    result.set_status(order.VolumeTraded > 0
                        ? order_result_t::PARTIAL
                        : order_result_t::CANCEL);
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

        exchange_imp_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password, CThostFtdcTraderApi* phost)
          : _imp_t(ip, broker.substr(0,3) == "rh_" ? broker.substr(3) : broker, user, password, THOST_TERT_QUICK, phost, false),
            user_(user), broker_(broker.substr(0,3) == "rh_" ? broker.substr(3) : broker)
        {
            set_loginreq_field(login_);
        }

        virtual void OnRspUserLogin(CThostFtdcRspUserLoginField* pRspUserLogin, CThostFtdcRspInfoField* pRspInfo, int nRequestID, bool bIsLast) override final
        {
            if (pRspInfo && !pRspInfo->ErrorID && pRspUserLogin)
            {
                CThostFtdcSettlementInfoConfirmField req;
                memset(&req, 0, sizeof(req));
                strcpy_s(req.BrokerID, pRspUserLogin->BrokerID);
                strcpy_s(req.InvestorID, pRspUserLogin->UserID);
                phost_->ReqSettlementInfoConfirm(&req, nRequestID);
                id_ = atoi(pRspUserLogin->MaxOrderRef);
                PLOUTUS_LOGD("OnRspUserLogin MaxOrderRef: {}", id_);
            }

            _imp_t::OnRspUserLogin(pRspUserLogin, pRspInfo, nRequestID, bIsLast);
        }

    private:
        std::string user_;
        std::string appid_;
        std::string broker_;
        std::string authcode_;
        std::atomic<uint64_t> id_;
        std::unordered_map<int, std::string> id_jys;
        std::unordered_map<int, std::string> id_orderSysId;

        std::map<int, std::shared_ptr<query_depth_result>> pending_depth_;
        std::map<int, std::shared_ptr<query_position_t>> pending_position_;
        std::map<int, std::shared_ptr<query_placeorder_t>> pending_placeorder_;
        std::map<int, std::shared_ptr<query_instrument_result>> pending_instr_;
        std::map<int, std::shared_ptr<query_commission_result>> pending_commiss_;
        std::map<int, std::shared_ptr<query_customercapital_t>> pending_customercapital_;

        void erase_pending_query(int id)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            pending_depth_.erase(id);
            pending_position_.erase(id);
            pending_placeorder_.erase(id);
            pending_instr_.erase(id);
            pending_commiss_.erase(id);
            pending_customercapital_.erase(id);
        }

        void put_pending_depth(int id, std::shared_ptr<query_depth_result> buf)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            pending_depth_[id] = std::move(buf);
        }

        void put_pending_position(int id, std::shared_ptr<query_position_t> buf)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            pending_position_[id] = std::move(buf);
        }

        void put_pending_placeorder(int id, std::shared_ptr<query_placeorder_t> buf)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            pending_placeorder_[id] = std::move(buf);
        }

        void put_pending_instr(int id, std::shared_ptr<query_instrument_result> buf)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            pending_instr_[id] = std::move(buf);
        }

        void put_pending_commiss(int id, std::shared_ptr<query_commission_result> buf)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            pending_commiss_[id] = std::move(buf);
        }

        void put_pending_customercapital(int id, std::shared_ptr<query_customercapital_t> buf)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            pending_customercapital_[id] = std::move(buf);
        }

        std::shared_ptr<query_depth_result> find_pending_depth(int id)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            auto it = pending_depth_.find(id);
            return it == pending_depth_.end() ? nullptr : it->second;
        }

        std::shared_ptr<query_position_t> find_pending_position(int id)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            auto it = pending_position_.find(id);
            return it == pending_position_.end() ? nullptr : it->second;
        }

        std::shared_ptr<query_placeorder_t> find_pending_placeorder(int id)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            auto it = pending_placeorder_.find(id);
            return it == pending_placeorder_.end() ? nullptr : it->second;
        }

        std::shared_ptr<query_instrument_result> find_pending_instr(int id)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            auto it = pending_instr_.find(id);
            return it == pending_instr_.end() ? nullptr : it->second;
        }

        std::shared_ptr<query_commission_result> find_pending_commiss(int id)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            auto it = pending_commiss_.find(id);
            return it == pending_commiss_.end() ? nullptr : it->second;
        }

        std::shared_ptr<query_customercapital_t> find_pending_customercapital(int id)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            auto it = pending_customercapital_.find(id);
            return it == pending_customercapital_.end() ? nullptr : it->second;
        }

        std::shared_ptr<query_depth_result> take_pending_depth(int id)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            auto it = pending_depth_.find(id);
            if (it == pending_depth_.end())
                return nullptr;
            auto buf = it->second;
            pending_depth_.erase(it);
            return buf;
        }

        std::shared_ptr<query_position_t> take_pending_position(int id)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            auto it = pending_position_.find(id);
            if (it == pending_position_.end())
                return nullptr;
            auto buf = it->second;
            pending_position_.erase(it);
            return buf;
        }

        std::shared_ptr<query_placeorder_t> take_pending_placeorder(int id)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            auto it = pending_placeorder_.find(id);
            if (it == pending_placeorder_.end())
                return nullptr;
            auto buf = it->second;
            pending_placeorder_.erase(it);
            return buf;
        }

        std::shared_ptr<query_instrument_result> take_pending_instr(int id)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            auto it = pending_instr_.find(id);
            if (it == pending_instr_.end())
                return nullptr;
            auto buf = it->second;
            pending_instr_.erase(it);
            return buf;
        }

        std::shared_ptr<query_commission_result> take_pending_commiss(int id)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            auto it = pending_commiss_.find(id);
            if (it == pending_commiss_.end())
                return nullptr;
            auto buf = it->second;
            pending_commiss_.erase(it);
            return buf;
        }

        std::shared_ptr<query_customercapital_t> take_pending_customercapital(int id)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            auto it = pending_customercapital_.find(id);
            if (it == pending_customercapital_.end())
                return nullptr;
            auto buf = it->second;
            pending_customercapital_.erase(it);
            return buf;
        }
};

void td_exchange_t::send(msg_t& req, std::shared_ptr<receptor_i> recptor)
{
    return impl_->send(req, recptor);
}

td_exchange_t::td_exchange_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password)
  : impl_(std::make_unique<exchange_imp_t>(ip, broker, user, password))
{
    impl_->run();
}

td_exchange_t::td_exchange_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password, const std::string& appid, const std::string& authcode)
  : impl_(std::make_unique<exchange_imp_t>(ip, broker, user, password, appid, authcode))
{
    impl_->run();
}

td_exchange_t::~td_exchange_t()
{
}

