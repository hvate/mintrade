/*
 * 2026 Hvate
 * All rights reserved.
 */

#include "td_exchange_t.h"
#include "ctp_order_report.h"
#include "ThostFtdcTraderApi.h"
#include "ploutus/exchange/ftdc/td_exchange_imp_t.h"

#include <map>
#include <optional>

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
        CThostFtdcTraderApi* create_trader_api()
        {
            return CThostFtdcTraderApi::CreateFtdcTraderApi();
        }

    public:
        exchange_imp_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password)
          : exchange_imp_t(ip, broker, user, password, CThostFtdcTraderApi::CreateFtdcTraderApi())
        {
        }

        exchange_imp_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password, const std::string& appid, const std::string& authcode)
          : exchange_imp_t(ip, broker, user, password, create_trader_api())
        {
                appid_ = appid;
                authcode_ = authcode;
        }

        using _imp_t::run;
        using _imp_t::send;
        using _imp_t::shutdown;
        using _imp_t::set_external_order_receptor;
        using _imp_t::set_session_receptor;

        void reconcile_order(uint64_t td_id, const std::string& session, const std::string& contract,
                             const std::shared_ptr<receptor_i>& receptor)
        {
            if (session.empty())
            {
                return;
            }

            const int id = next_request_id();
            const auto now = std::chrono::steady_clock::now();
            recovery_query_t query;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                for (auto it = recovery_queries_.begin(); it != recovery_queries_.end();)
                {
                    auto& previous = it->second;
                    const auto owner = previous.receptor.lock();
                    if (!owner)
                    {
                        it = recovery_queries_.erase(it);
                        continue;
                    }

                    if (owner == receptor)
                    {
                        if (!previous.awaiting_trades && now - previous.sent < std::chrono::seconds(20))
                        {
                            return;
                        }

                        if (previous.awaiting_trades)
                        {
                            query.order = previous.order;
                        }
                        recovery_queries_.erase(it);
                        break;
                    }
                    ++it;
                }
                query.receptor = receptor;
                query.order_ref = format_order_ref(td_id);
                query.session = session;
                query.contract = contract;
                query.sent = now;
                recovery_queries_.emplace(id, query);
            }

            int rc;
            if (query.order)
            {
                CThostFtdcQryTradeField request{};
                strcpy_s(request.BrokerID, broker_.c_str());
                strcpy_s(request.InvestorID, user_.c_str());
                strcpy_s(request.InstrumentID, contract.c_str());
                strcpy_s(request.ExchangeID, query.order->ExchangeID);
                rc = phost_->ReqQryTrade(&request, id);
            }
            else
            {
                CThostFtdcQryOrderField request{};
                strcpy_s(request.BrokerID, broker_.c_str());
                strcpy_s(request.InvestorID, user_.c_str());
                strcpy_s(request.InstrumentID, contract.c_str());
                rc = phost_->ReqQryOrder(&request, id);
            }

            if (rc != 0)
            {
                std::lock_guard<std::mutex> lock(mutex_);
                recovery_queries_.erase(id);
                PLOUTUS_LOGW("[ctp][reconcile] query failed request_id={} rc={}", id, rc);
            }
        }

        virtual bool needs_authenticate() const override { return !appid_.empty(); }

        virtual int do_authenticate() override
        {
            PLOUTUS_LOGI("[ctp][auth] authenticate starting");
            static const char* version = phost_->GetApiVersion();
            PLOUTUS_LOGI("[ctp] api version={}", version);

            CThostFtdcReqAuthenticateField field;
            memset(&field, 0, sizeof(field));
            strcpy_s(field.BrokerID, login_.BrokerID);
            strcpy_s(field.UserID, login_.UserID);
            strcpy_s(field.UserProductInfo, "YYKJTRADER");
            strcpy_s(field.AppID, appid_.c_str());
            strcpy_s(field.AuthCode, authcode_.c_str());
            PLOUTUS_LOGI("[ctp][auth] authenticate request sent");
            return phost_->ReqAuthenticate(&field, 10000);
        }

        void OnRspAuthenticate(CThostFtdcRspAuthenticateField* pRspAuthenticateField, CThostFtdcRspInfoField* pRspInfo, int nRequestID, bool bIsLast)
        {
            PLOUTUS_LOGD("[ctp][auth] OnRspAuthenticate");
            if (pRspInfo != NULL && pRspInfo->ErrorID == 0)
            {
                PLOUTUS_LOGI("[ctp][auth] authenticate succeeded");
                set_loginreq_field(login_);
                phost_->ReqUserLogin(&login_, next_request_id());
            }
            else
            {
                PLOUTUS_LOGE("[ctp][auth] authenticate failed error_id={}", pRspInfo ? pRspInfo->ErrorID : -1);
                complete_login_attempt(false);
                publish_session(ploutus::protobuf::td_session_t::LOGIN_FAILED, pRspInfo ? pRspInfo->ErrorID : -1,
                    "authenticate failed");
            }
        }

        virtual void OnFrontDisconnected(int nReason) override final
        {
            PLOUTUS_LOGW("[ctp] front disconnected broker={} user={} reason={}", login_.BrokerID, login_.UserID, nReason);
            publish_session(ploutus::protobuf::td_session_t::DISCONNECTED, nReason, "front disconnected");
        }

        virtual void OnHeartBeatWarning(int nTimeLapse) override final
        {
            PLOUTUS_LOGW("[ctp] heartbeat timeout broker={} user={} time_lapse={}", login_.BrokerID, login_.UserID, nTimeLapse);
        }

        virtual void OnRspError(CThostFtdcRspInfoField* pRspInfo, int nRequestID, bool bIsLast) override final
        {
            if (pRspInfo && pRspInfo->ErrorID != 0)
            {
                PLOUTUS_LOGW("[ctp] OnRspError error_id={} error_msg={} request_id={}", pRspInfo->ErrorID, pRspInfo->ErrorMsg, nRequestID);
            }

            if (bIsLast)
            {
                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    if (recovery_queries_.erase(nRequestID))
                    {
                        return;
                    }
                }
                fail_query_rsp(nRequestID, pRspInfo ? pRspInfo->ErrorID : -1);
            }
        }

        virtual void OnRspQryDepthMarketData(CThostFtdcDepthMarketDataField* pDepthMarketData, CThostFtdcRspInfoField* pRspInfo, int nRequestID, bool bIsLast) override final
        {
            PLOUTUS_LOGD("[ctp][query] OnRspQryDepthMarketData");
            auto depth_data = find_pending_depth(nRequestID);
            if (!depth_data)
            {
                PLOUTUS_LOGW("[ctp][query] QryDepthMarketData unknown request_id={}", nRequestID);
                if (bIsLast && pRspInfo && pRspInfo->ErrorID != 0)
                {
                    fail_query_rsp(nRequestID, pRspInfo->ErrorID);
                }
                return;
            }

            if(pDepthMarketData)
            {
                PLOUTUS_LOGD("[ctp][query] depth is_last={} {} {} {} {} {} {} {} {} {} {}", bIsLast,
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
                    PLOUTUS_LOGW("[ctp][query] QryDepthMarketData failed error_id={} error_msg={}", pRspInfo->ErrorID, pRspInfo->ErrorMsg);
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
            PLOUTUS_LOGD("[ctp][query] OnRspQryInstrumentCommissionRate");
            auto commiss_data = find_pending_commiss(nRequestID);
            if (!commiss_data)
            {
                PLOUTUS_LOGW("[ctp][query] QryInstrumentCommissionRate unknown request_id={}", nRequestID);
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
                PLOUTUS_LOGW("[ctp][query] QryInstrumentCommissionRate failed error_id={} error_msg={}", pRspInfo->ErrorID, pRspInfo->ErrorMsg);
            }

            std::shared_ptr<query_result_impt_t> q(new query_result_impt_t);
            q->commission = commiss_data;
            q->id = std::to_string(nRequestID);
            q->type = query_result_impt_t::COMMISS;
            OnRtnQueryResult(q);
        }

        virtual void OnRspQryInstrument(CThostFtdcInstrumentField* pInstrument, CThostFtdcRspInfoField* pRspInfo, int nRequestID, bool bIsLast) override final
        {
            PLOUTUS_LOGD("[ctp][query] OnRspQryInstrument");
            auto instr_data = find_pending_instr(nRequestID);
            if (!instr_data)
            {
                PLOUTUS_LOGW("[ctp][query] QryInstrument unknown request_id={}", nRequestID);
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
                    PLOUTUS_LOGW("[ctp][query] QryInstrument failed error_id={} error_msg={}", pRspInfo->ErrorID, pRspInfo->ErrorMsg);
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
                PLOUTUS_LOGW("[ctp][query] QryInvestorPosition unknown request_id={}", nRequestID);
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
                    PLOUTUS_LOGW("[ctp] unknown PosiDirection={} contract={}", pInv->PosiDirection, pInv->InstrumentID);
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
                PLOUTUS_LOGW("[ctp][query] QryInvestorPosition failed error_id={} error_msg={}", pRspInfo->ErrorID, pRspInfo->ErrorMsg);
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
            PLOUTUS_LOGD("[ctp][query] OnRspQryTradingAccount request_id={} is_last={}", nRequestID, bIsLast);
            auto customercapital_data = find_pending_customercapital(nRequestID);
            if (!customercapital_data)
            {
                PLOUTUS_LOGW("[ctp][query] QryTradingAccount unknown request_id={}", nRequestID);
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
                data->set_currmargin(pTradingAccount->CurrMargin);
                data->set_commission(pTradingAccount->Commission);
                data->set_close_profit(pTradingAccount->CloseProfit);
                data->set_position_profit(pTradingAccount->PositionProfit);
            }

            if(bIsLast)
            {
                customercapital_data = take_pending_customercapital(nRequestID);
                if (pRspInfo && pRspInfo->ErrorID != 0)
                {
                    PLOUTUS_LOGW("[ctp][query] QryTradingAccount failed error_id={} error_msg={}", pRspInfo->ErrorID, pRspInfo->ErrorMsg);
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
            PLOUTUS_LOGD("[ctp][query] OnRspQryOrder request_id={} is_last={}", nRequestID, bIsLast);
            if (on_recovery_order(nRequestID, pOrder, pRspInfo, bIsLast))
            {
                return;
            }

            auto placeorder_data = find_pending_placeorder(nRequestID);
            if (!placeorder_data)
            {
                PLOUTUS_LOGW("[ctp][query] QryOrder unknown request_id={}", nRequestID);
                if (bIsLast && pRspInfo && pRspInfo->ErrorID != 0)
                {
                    fail_query_rsp(nRequestID, pRspInfo->ErrorID);
                }
                return;
            }

            if(pOrder)
            {
                PLOUTUS_LOGD("[ctp] CThostFtdcOrderField:Contract {} OrderSysId {} OrderStatus {} OrderSubmitStatus " 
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
                data->set_broker_session(session_key(pOrder->TradingDay, pOrder->FrontID, pOrder->SessionID));
                remember_exchange_code(pOrder->OrderSysID, pOrder->ExchangeID);

                if (pOrder->OrderSubmitStatus == THOST_FTDC_OSS_Accepted && (pOrder->OrderStatus == THOST_FTDC_OST_PartTradedQueueing || pOrder->OrderStatus == THOST_FTDC_OST_NoTradeQueueing))
                {
                    data->set_done(false);
                    // 只恢复本会话的在途委托映射：OrderRef 仅在 FrontID/SessionID 内唯一，
                    // 其他会话的委托写进来会覆盖本会话同号订单的交易所编号
                    if (pOrder->FrontID == login_rsp_.FrontID && pOrder->SessionID == login_rsp_.SessionID)
                    {
                        std::unique_lock<std::mutex> lock(mutex_);
                        id_jys[num_id] = pOrder->ExchangeID;
                        id_orderSysId[num_id] = pOrder->OrderSysID;
                    }
                }
                else 
                {
                    data->set_done(true);
                }
            }
            else 
            {
                PLOUTUS_LOGD("[ctp][query] OnRspQryOrder empty result");
            }

            if(bIsLast)
            {
                placeorder_data = take_pending_placeorder(nRequestID);
                if (pRspInfo && pRspInfo->ErrorID != 0)
                {
                    PLOUTUS_LOGW("[ctp][query] QryOrder failed error_id={} error_msg={}", pRspInfo->ErrorID, pRspInfo->ErrorMsg);
                    fail_query_rsp(nRequestID, pRspInfo->ErrorID);
                    return;
                }

                placeorder_data->set_succeed(true);
                std::shared_ptr<query_result_impt_t> q(new query_result_impt_t);
                q->type = query_result_impt_t::PLACEORDER;
                q->placeorder = placeorder_data;
                q->id = std::to_string(nRequestID);
                OnRtnQueryResult(q);
            }        
        }

    private:
        struct recovery_query_t
        {
            std::weak_ptr<receptor_i> receptor;
            std::string session;
            std::string order_ref;
            std::string contract;
            std::chrono::steady_clock::time_point sent;
            std::optional<CThostFtdcOrderField> order;
            std::map<std::string, CThostFtdcTradeField> trades;
            bool awaiting_trades = false;
        };

        std::map<int, recovery_query_t> recovery_queries_;

        static std::string session_key(const char* day, int front, int session)
        {
            return std::string(day) + "/" + std::to_string(front) + "/" + std::to_string(session);
        }

        void stamp_order_session(order_result_t& report) override
        {
            std::lock_guard<std::mutex> lock(mutex_);
            report.set_broker_session(session_key(login_rsp_.TradingDay, login_rsp_.FrontID, login_rsp_.SessionID));
            report.set_cancel_ready(false);
        }

        // 私有流断点续传：断线期间的委托 / 成交回报在重连后补发。
        // 续传会带来其他会话的历史回报，由下面两项归属核对挡掉。
        int private_topic_resume() const override
        {
            return THOST_TERT_RESUME;
        }

        bool do_order_report_matches(const CThostFtdcOrderField& order, const order_result_t& tracked) override
        {
            return ctp::order_session_matches(tracked.broker_session(), order.FrontID, order.SessionID);
        }

        bool do_trade_report_matches(const CThostFtdcTradeField& trade, const order_result_t& tracked) override
        {
            std::string known_exchange;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                const auto it = id_jys.find(tracked.local_id());
                if (it != id_jys.end())
                {
                    known_exchange = it->second;
                }
            }
            return ctp::trade_matches_order(trade.OrderSysID, trade.ExchangeID, tracked.exchange_id(), known_exchange);
        }

        bool on_recovery_order(int id, const CThostFtdcOrderField* row, const CThostFtdcRspInfoField* error, bool last)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            auto it = recovery_queries_.find(id);
            if (it == recovery_queries_.end())
            {
                return false;
            }

            if (error && error->ErrorID)
            {
                recovery_queries_.erase(it);
                return true;
            }

            auto& query = it->second;
            if (row && ctp::order_ref_digits(query.order_ref) == ctp::order_ref_digits(row->OrderRef) && query.contract == row->InstrumentID
                && query.session == session_key(row->TradingDay, row->FrontID, row->SessionID))
            {
                query.order = *row;
                strcpy_s(query.order->OrderRef, query.order_ref.c_str());
            }

            if (!last)
            {
                return true;
            }

            if (query.order && query.order->VolumeTraded > 0 && query.order->OrderSysID[0] && query.order->ExchangeID[0])
            {
                query.awaiting_trades = true;
                return true;
            }

            auto completed = std::move(query);
            recovery_queries_.erase(it);
            lock.unlock();
            auto receptor = completed.receptor.lock();
            if (receptor && completed.order && completed.order->VolumeTraded == 0)
            {
                replay_order_report(*completed.order, receptor);
            }
            return true;
        }

        void OnRspQryTrade(CThostFtdcTradeField* row, CThostFtdcRspInfoField* error, int id, bool last) override
        {
            std::unique_lock<std::mutex> lock(mutex_);
            auto it = recovery_queries_.find(id);
            if (it == recovery_queries_.end() || !it->second.order)
            {
                return;
            }

            if (error && error->ErrorID)
            {
                recovery_queries_.erase(it);
                return;
            }

            auto& query = it->second;
            const auto& order = *query.order;
            if (row && ctp::belongs_to_exchange_order(order, *row))
            {
                auto trade = *row;
                strcpy_s(trade.OrderRef, query.order_ref.c_str());
                query.trades.emplace(trade.TradeID, trade);
            }

            if (!last)
            {
                return;
            }

            auto completed = std::move(query);
            recovery_queries_.erase(it);
            lock.unlock();
            auto receptor = completed.receptor.lock();
            int64_t volume = 0;
            for (const auto& entry : completed.trades)
            {
                volume += entry.second.Volume;
            }

            if (receptor && volume == completed.order->VolumeTraded)
            {
                for (const auto& entry : completed.trades)
                {
                    replay_order_report(entry.second, receptor);
                }
                replay_order_report(*completed.order, receptor);
            }
        }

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

            PLOUTUS_LOGW("[ctp][query] unsupported kind={} id={}", static_cast<int>(query.kind()), id);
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
            const std::string order_ref = format_order_ref(from.local_id());
            strcpy_s(to.OrderRef, order_ref.c_str());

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

                // 其他会话 / 上次运行的委托：按交易所委托编号找交易所代码
                const auto code = exchange_code_by_sys_id_.find(from.exchange_id());
                if (code != exchange_code_by_sys_id_.end())
                {
                    // OrderRef 只在原会话内有意义：清空，避免撤单应答撞上本会话同号的订单
                    to.OrderRef[0] = '\0';
                    strcpy_s(to.ExchangeID, code->second.c_str());
                    to.ActionFlag = THOST_FTDC_AF_Delete;
                    strcpy_s(to.OrderSysID, from.exchange_id().c_str());
                    return;
                }

                PLOUTUS_LOGW("[ctp] unknown order in this session local_id={} exch_id={}", from.local_id(), from.exchange_id());
            }
        }

        int do_submit_order(CThostFtdcInputOrderField& order, int request_id) override final
        {
            return phost_->ReqOrderInsert(&order, request_id);
        }

        int do_submit_cancel(CThostFtdcInputOrderActionField& action, int request_id) override final
        {
            return phost_->ReqOrderAction(&action, request_id);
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

            const std::string order_ref = format_order_ref(id_++);
            strcpy_s(to.OrderRef, order_ref.c_str());
            return order_ref;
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

        std::string do_get_td_trade_key(const CThostFtdcTradeField& trade) override final
        {
            return trade.TradeID;
        }

        virtual std::string do_get_td_order_id(const CThostFtdcOrderField& order) override final
        {
            return order.OrderRef;
        }

        virtual std::string do_get_td_order_id(const CThostFtdcInputOrderActionField& action) override final
        {
            return action.OrderRef;
        }

        virtual std::string do_get_action_exch_id(const CThostFtdcInputOrderActionField& action) override final
        {
            return action.OrderSysID;
        }

        virtual bool do_td2proto_result(const CThostFtdcInputOrderField& order, const CThostFtdcRspInfoField& resp, order_result_t& result) override final
        {
            // PLACE 仅 OnRspOrderInsert。成功 Rsp 在 SimNow 常缺席。
            // true → handle 推 ORD_STS（ErrorID!=0 时 base 已设 REJECT）；false → 不推。
            // 真正 ACCEPT 只来自 ORDER + 非空 OrderSysID，避免成功 PLACE 再推一次空 exchange_id。
            PLOUTUS_LOGD("[ctp] Receive place order response, broker_id={} investor_id={} contract={} order_ref={} user_id={} error_id={}", 
                order.BrokerID, order.InvestorID, order.InstrumentID, order.OrderRef, order.UserID, resp.ErrorID);
            return resp.ErrorID != 0;  // 拒单推 REJECT；成功静默
        }

        bool register_cancel_identifiers(order_result_t& result, const char* exchange, const char* system_id)
        {
            if (!exchange[0] || !system_id[0] || !result.exchange_id().empty() || result.done() || result.cancel_volume() != 0)
            {
                return false;
            }

            std::lock_guard<std::mutex> lock(mutex_);
            id_jys[result.local_id()] = exchange;
            result.set_exchange_id(system_id);
            result.set_cancel_ready(true);
            return true;
        }

        virtual bool do_td2proto_result(const CThostFtdcTradeField& trade, order_result_t& result) override final
        {
            PLOUTUS_LOGD("[ctp] Receive trade result response, ExchangeID={} TradeID={} Direction={} " 
                "OrderSysID={} ExchangeInstID={} Price={} Volume={} TradeTime={}:{} OrderLocalID={} SequenceNo={}",
                trade.ExchangeID, trade.TradeID, trade.Direction, trade.OrderSysID, trade.ExchangeInstID, 
                trade.Price, trade.Volume, trade.TradeDate, trade.TradeTime, trade.OrderLocalID, trade.SequenceNo);

            const int64_t volume = trade.Direction == THOST_FTDC_D_Buy ? trade.Volume : -trade.Volume;
            ctp::apply_fill_report(volume, trade.Price, result);
            register_cancel_identifiers(result, trade.ExchangeID, trade.OrderSysID);
            return true;
        }

        virtual void get_result_from_td(const CThostFtdcOrderField& order, order_result_t& result) override final
        {
            PLOUTUS_LOGD("[ctp] CThostFtdcOrderField:Contract={} OrderSysId={} OrderStatus={} "
                "OrderSubmitStatus={} VolumeTotalOriginal={} VolumeTraded={} VolumeTotal={} OrderRef={} ExchangeID={}",
                order.InstrumentID,order.OrderSysID, order.OrderStatus, order.OrderSubmitStatus, 
                order.VolumeTotalOriginal , order.VolumeTraded, order.VolumeTotal, order.OrderRef, order.ExchangeID);
        
            result.set_local_id(parse_order_ref_id(order.OrderRef));
            result.set_exchange_id(order.OrderSysID);
            result.set_contract(order.InstrumentID);
            result.set_broker_session(session_key(order.TradingDay, order.FrontID, order.SessionID));
            remember_exchange_code(order.OrderSysID, order.ExchangeID);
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

            PLOUTUS_LOGD("[ctp][td2proto_result] rebuild order_result local_id={} exch_id={}", result.local_id(), result.exchange_id());
        }

        virtual bool do_td2proto_result(const CThostFtdcOrderField& order, order_result_t& result) override final
        {
            PLOUTUS_LOGD("[ctp] CThostFtdcOrderField, Contract={} OrderSysId={} OrderStatus={} "
                "OrderSubmitStatus={} VolumeTotalOriginal={} VolumeTraded={} VolumeTotal={} OrderRef={} ExchangeID={}", 
                order.InstrumentID,order.OrderSysID, order.OrderStatus, order.OrderSubmitStatus, 
                order.VolumeTotalOriginal, order.VolumeTraded, order.VolumeTotal, order.OrderRef, order.ExchangeID);
        
            if (order.OrderSubmitStatus == THOST_FTDC_OSS_InsertSubmitted)
            {
                if(order.OrderStatus == THOST_FTDC_OST_Unknown)
                {
                    return false;
                }
                else if ( order.OrderStatus == THOST_FTDC_OST_Canceled)
                {
                    const int64_t sign = order.Direction == THOST_FTDC_D_Buy ? 1 : -1;
                    return ctp::apply_cancel_report(sign * order.VolumeTraded, result);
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
                result.set_status(order_result_t::CANCEL_REJECTED);
                result.set_done(false);
                return true;
            }
            else if (order.OrderSubmitStatus == THOST_FTDC_OSS_Accepted)
            {
                if (order.OrderStatus == THOST_FTDC_OST_Canceled
                    || order.OrderStatus == THOST_FTDC_OST_PartTradedNotQueueing
                    || order.OrderStatus == THOST_FTDC_OST_NoTradeNotQueueing)
                {
                    const int64_t sign = order.Direction == THOST_FTDC_D_Buy ? 1 : -1;
                    return ctp::apply_cancel_report(sign * order.VolumeTraded, result);
                }
            }

            if (register_cancel_identifiers(result, order.ExchangeID, order.OrderSysID))
            {
                result.set_status(result.filled_volume() ? order_result_t::PARTIAL : order_result_t::ACCEPT);
                return true;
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
                // 重连后新会话的 MaxOrderRef 可能小于本进程已用过的值；只增不减，避免 Td 单号与仍在挂的旧单重复
                const uint64_t next = std::strtoull(pRspUserLogin->MaxOrderRef, nullptr, 10) + 1;
                uint64_t current = id_.load();
                while (current < next && !id_.compare_exchange_weak(current, next))
                {
                }
                PLOUTUS_LOGI("[ctp] login max_order_ref={}", id_);
            }

            _imp_t::OnRspUserLogin(pRspUserLogin, pRspInfo, nRequestID, bIsLast);
        }

    private:
        std::string user_;
        std::string appid_;
        std::string broker_;
        std::string authcode_;
        std::atomic<uint64_t> id_{0};
        std::unordered_map<uint64_t, std::string> id_jys;
        std::unordered_map<uint64_t, std::string> id_orderSysId;
        std::unordered_map<std::string, std::string> exchange_code_by_sys_id_;  // OrderSysID → 交易所代码（所有会话）

        void remember_exchange_code(const char* order_sys_id, const char* exchange_code)
        {
            if (!order_sys_id[0] || !exchange_code[0])
            {
                return;
            }

            std::unique_lock<std::mutex> lock(mutex_);
            exchange_code_by_sys_id_[order_sys_id] = exchange_code;
        }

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

        static std::string format_order_ref(const uint64_t id)
        {
            std::ostringstream oss;
            oss << std::setfill(' ')
                << std::setw(sizeof(TThostFtdcOrderRefType) - 1)
                << id;
            return oss.str();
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

void td_exchange_t::reconcile_order(uint64_t td_id, const std::string& session, const std::string& contract,
                                    const std::shared_ptr<receptor_i>& receptor)
{
    impl_->reconcile_order(td_id, session, contract, receptor);
}

void td_exchange_t::set_external_order_receptor(const std::shared_ptr<receptor_i>& receptor)
{
    impl_->set_external_order_receptor(receptor);
}

void td_exchange_t::set_session_receptor(const std::shared_ptr<receptor_i>& receptor)
{
    impl_->set_session_receptor(receptor);
}

void td_exchange_t::send(msg_t& req, std::shared_ptr<receptor_i> receptor)
{
    if (req.type == msg_t::BAT_PLC_ORD)
    {
        const auto& batch = *static_cast<const batch_place_order_t*>(req.buf);
        for (const auto& order : batch.order_list())
        {
            auto single = order;
            msg_t request = { msg_t::PLC_ORD, &single };
            impl_->send(request, receptor);
        }
        return;
    }

    impl_->send(req, receptor);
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

void td_exchange_t::shutdown()
{
    impl_->shutdown();
}

