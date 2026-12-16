/*
 * 2026 Hvate
 * All rights reserved.
 *
 * td_exchange_t — 用 CThostFtdcTraderApi 实例化 FTDC 交易模板：报单、撤单、查询的字段转换，流文件目录，OrderRef 预取，续传回报的归属核对。
 */

#include "td_exchange_t.h"
#include "ctp_order_report.h"
#include "ThostFtdcTraderApi.h"
#include "ploutus/utils/gbk_to_utf8.h"
#include "ploutus/exchange/ftdc/td_exchange_imp_t.h"

#include <boost/filesystem.hpp>

#include <map>
#include <cctype>
#include <optional>
#include <stdexcept>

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

std::string ctp::td_flow_path(const std::string& broker, const std::string& user, const std::string& flow_dir)
{
    // 账户字段只留安全字符，拼出来的目录不会跑到别处
    const auto safe = [](std::string text) {
        for (auto& c : text)
        {
            const auto uc = static_cast<unsigned char>(c);
            if (!std::isalnum(uc) && c != '-' && c != '_' && c != '.') c = '_';
        }
        return text;
    };

    auto path = flow_dir.empty() ? "ctp_flow/td_" + safe(broker) + "_" + safe(user) : flow_dir;
    if (path.back() != '/') path += '/';
    return path;
}

std::string ctp::make_td_flow_dir(const std::string& broker, const std::string& user, const std::string& flow_dir)
{
    const auto path = td_flow_path(broker, user, flow_dir);
    // 去掉结尾的 '/' 再建：有的 Boost 版本对带结尾分隔符的路径报错；只剩 "/" 时是根目录，不用建
    const auto dir = path.substr(0, path.size() - 1);
    if (dir.empty()) return path;

    boost::system::error_code ec;
    boost::filesystem::create_directories(dir, ec);
    if (ec) throw std::runtime_error("cannot create ctp flow dir " + path + ": " + ec.message());
    return path;
}

class td_exchange_t::exchange_imp_t : private _imp_t
{
    private:
        // 先建好流文件目录再建 API：CTP 拿这个目录直接拼文件名，目录不在就记不下续传位置
        static CThostFtdcTraderApi* create_trader_api(const std::string& broker, const std::string& user, const std::string& flow_dir)
        {
            const auto path = make_td_flow_dir(broker, user, flow_dir);
            return CThostFtdcTraderApi::CreateFtdcTraderApi(path.c_str());
        }

    public:
        exchange_imp_t(const std::string& ip,
            const std::string& broker,
            const std::string& user,
            const std::string& password,
            const std::string& appid,
            const std::string& authcode,
            const std::string& flow_dir)
              : exchange_imp_t(ip, broker, user, password, create_trader_api(broker, user, flow_dir))
        {
            try
            {
                appid_ = appid;
                authcode_ = authcode;
            }
            catch (...)
            {
                if (phost_) phost_->Release();
                throw;
            }
        }

        using _imp_t::run;
        using _imp_t::send;
        using _imp_t::shutdown;
        using _imp_t::set_session_receptor;
        using _imp_t::set_external_order_receptor;

        // 单号和会话在同一把锁里取：登录时两者一起换，不会拿到新会话的号配旧会话
        bool reserve_order_ref(uint64_t& td_id, std::string& session)
        {
            std::unique_lock<std::mutex> lock(ref_mutex_);
            if (session_key_.empty()) return false;

            td_id = id_++;
            session = session_key_;
            return true;
        }

        void reconcile_order(uint64_t td_id, const std::string& session, const std::string& contract,
                             const std::shared_ptr<receptor_i>& receptor)
        {
            if (session.empty()) return;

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
                        if (!previous.awaiting_trades && now - previous.sent < std::chrono::seconds(20)) return;

                        if (previous.awaiting_trades) query.order = previous.order;
                        recovery_queries_.erase(it);
                        break;
                    }
                    ++it;
                }
                query.sent = now;
                query.session   = session;
                query.receptor  = receptor;
                query.contract  = contract;
                query.order_ref = format_order_ref(td_id);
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

        void OnRspAuthenticate(CThostFtdcRspAuthenticateField* pRspAuthenticateField, CThostFtdcRspInfoField* pRspInfo, int nRequestID, bool bIsLast) override
        {
            if ((pRspInfo != NULL) && (pRspInfo->ErrorID == 0))
            {
                PLOUTUS_LOGI("[ctp][auth] authenticate succeeded");
                request_login();
            }
            else
            {
                PLOUTUS_LOGE("[ctp][auth] authenticate failed error_id={} error_msg={}", pRspInfo ? pRspInfo->ErrorID : -1,
                    pRspInfo ? ploutus::utils::gbk_to_utf8(pRspInfo->ErrorMsg) : std::string("null pRspInfo"));
                fail_login(pRspInfo ? pRspInfo->ErrorID : -1, "authenticate failed");
            }
        }

        virtual void OnHeartBeatWarning(int nTimeLapse) override final
        {
            PLOUTUS_LOGW("[ctp] heartbeat timeout broker={} user={} time_lapse={}", login_.BrokerID, login_.UserID, nTimeLapse);
        }

        virtual void OnRspError(CThostFtdcRspInfoField* pRspInfo, int nRequestID, bool bIsLast) override final
        {
            if (pRspInfo && pRspInfo->ErrorID != 0)
            {
                PLOUTUS_LOGW("[ctp] OnRspError error_id={} error_msg={} request_id={}", pRspInfo->ErrorID,
                    ploutus::utils::gbk_to_utf8(pRspInfo->ErrorMsg), nRequestID);
            }

            if (bIsLast)
            {
                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    if (recovery_queries_.erase(nRequestID)) return;
                }
                fail_query_rsp(nRequestID, pRspInfo ? pRspInfo->ErrorID : -1);
            }
        }

        virtual void OnRspQryDepthMarketData(CThostFtdcDepthMarketDataField* pDepthMarketData, CThostFtdcRspInfoField* pRspInfo, int nRequestID, bool bIsLast) override final
        {
            PLOUTUS_LOGD("[ctp][query] OnRspQryDepthMarketData");
            auto depth_data = pending_result<query_depth_result>(nRequestID);
            if (!depth_data)
            {
                PLOUTUS_LOGW("[ctp][query] QryDepthMarketData unknown request_id={}", nRequestID);
                return;
            }

            if(pDepthMarketData)
            {
                PLOUTUS_LOGD("[ctp][query] depth is_last={} {} {} {} {} {} {} {} {} {} {}", bIsLast,
                    pDepthMarketData->LastPrice, pDepthMarketData->PreClosePrice,
                    pDepthMarketData->OpenPrice, pDepthMarketData->TradingDay, pDepthMarketData->InstrumentID,pDepthMarketData->HighestPrice,
                    pDepthMarketData->LowestPrice, pDepthMarketData->UpperLimitPrice, pDepthMarketData->LowerLimitPrice, pDepthMarketData->Volume);

                auto data = depth_data->add_data();
                data->set_volume(pDepthMarketData->Volume);
                data->set_lastprice(pDepthMarketData->LastPrice);
                data->set_openprice(pDepthMarketData->OpenPrice);
                data->set_tradingday(pDepthMarketData->TradingDay);
                data->set_contract(pDepthMarketData->InstrumentID);
                data->set_lowestprice(pDepthMarketData->LowestPrice);
                data->set_openinterest(pDepthMarketData->OpenInterest);
                data->set_highestprice(pDepthMarketData->HighestPrice);
                data->set_precloseprice(pDepthMarketData->PreClosePrice);
                data->set_upperlimitprice(pDepthMarketData->UpperLimitPrice);
                data->set_lowerlimitprice(pDepthMarketData->LowerLimitPrice);
            }

            complete_ctp_query("QryDepthMarketData", nRequestID, pRspInfo, bIsLast);
        }

        virtual void OnRspQryInstrumentCommissionRate(CThostFtdcInstrumentCommissionRateField* pInstrumentCommissionRate, CThostFtdcRspInfoField* pRspInfo, int nRequestID, bool bIsLast) override
        {
            PLOUTUS_LOGD("[ctp][query] OnRspQryInstrumentCommissionRate");
            auto commiss_data = pending_result<query_commission_result>(nRequestID);
            if (!commiss_data)
            {
                PLOUTUS_LOGW("[ctp][query] QryInstrumentCommissionRate unknown request_id={}", nRequestID);
                return;
            }

            if(pInstrumentCommissionRate)
            {
                commiss_data->set_openratiobymoney(pInstrumentCommissionRate->OpenRatioByMoney);
                commiss_data->set_openratiobyvolume(pInstrumentCommissionRate->OpenRatioByVolume);
                commiss_data->set_closeratiobymoney(pInstrumentCommissionRate->CloseRatioByMoney);
                commiss_data->set_closeratiobyvolume(pInstrumentCommissionRate->CloseRatioByVolume);
                commiss_data->set_closetodayratiobymoney(pInstrumentCommissionRate->CloseTodayRatioByMoney);
                commiss_data->set_closetodayratiobyvolume(pInstrumentCommissionRate->CloseTodayRatioByVolume);
            }

            // 柜台没有这个合约的费率时只回一包空应答：按查询失败交付（succeed=false）
            if (bIsLast && !commiss_data->has_openratiobymoney() && !(pRspInfo && pRspInfo->ErrorID != 0))
            {
                PLOUTUS_LOGW("[ctp][query] QryInstrumentCommissionRate empty contract={}", commiss_data->contract());
                fail_query_rsp(nRequestID, -1);
                return;
            }
            complete_ctp_query("QryInstrumentCommissionRate", nRequestID, pRspInfo, bIsLast);
        }

        virtual void OnRspQryInstrument(CThostFtdcInstrumentField* pInstrument, CThostFtdcRspInfoField* pRspInfo, int nRequestID, bool bIsLast) override final
        {
            PLOUTUS_LOGD("[ctp][query] OnRspQryInstrument");
            auto instr_data = pending_result<query_instrument_result>(nRequestID);
            if (!instr_data)
            {
                PLOUTUS_LOGW("[ctp][query] QryInstrument unknown request_id={}", nRequestID);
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

            complete_ctp_query("QryInstrument", nRequestID, pRspInfo, bIsLast);
        }

        virtual void OnRspQryInvestorPosition(CThostFtdcInvestorPositionField* pInv, CThostFtdcRspInfoField* pRspInfo, int nRequestID, bool bIsLast) override
        {
            auto position_data = pending_result<query_position_t>(nRequestID);
            if (!position_data)
            {
                PLOUTUS_LOGW("[ctp][query] QryInvestorPosition unknown request_id={}", nRequestID);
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

            complete_ctp_query("QryInvestorPosition", nRequestID, pRspInfo, bIsLast);
        }

        virtual void OnRspQryTradingAccount(CThostFtdcTradingAccountField* pTradingAccount, CThostFtdcRspInfoField* pRspInfo, int nRequestID, bool bIsLast) override
        {
            PLOUTUS_LOGD("[ctp][query] OnRspQryTradingAccount request_id={} is_last={}", nRequestID, bIsLast);
            auto customercapital_data = pending_result<query_customercapital_t>(nRequestID);
            if (!customercapital_data)
            {
                PLOUTUS_LOGW("[ctp][query] QryTradingAccount unknown request_id={}", nRequestID);
                return;
            }

            if(pTradingAccount)
            {
                auto data = customercapital_data->add_info();
                data->set_availablecapital(pTradingAccount->Available);
                data->set_frozoncapital(pTradingAccount->FrozenCash);
                data->set_frozonmargin(pTradingAccount->FrozenMargin);
                data->set_frozoncommission(pTradingAccount->FrozenCommission);
                data->set_marketvalue(pTradingAccount->CurrMargin); // marketvalue 填的是保证金总额
                data->set_currmargin(pTradingAccount->CurrMargin);
                data->set_commission(pTradingAccount->Commission);
                data->set_close_profit(pTradingAccount->CloseProfit);
                data->set_position_profit(pTradingAccount->PositionProfit);
            }

            complete_ctp_query("QryTradingAccount", nRequestID, pRspInfo, bIsLast);
        }

        virtual void OnRspQryOrder(CThostFtdcOrderField* pOrder, CThostFtdcRspInfoField* pRspInfo, int nRequestID, bool bIsLast)
        {
            PLOUTUS_LOGD("[ctp][query] OnRspQryOrder request_id={} is_last={}", nRequestID, bIsLast);
            if (on_recovery_order(nRequestID, pOrder, pRspInfo, bIsLast)) return;

            auto placeorder_data = pending_result<query_placeorder_t>(nRequestID);
            if (!placeorder_data)
            {
                PLOUTUS_LOGW("[ctp][query] QryOrder unknown request_id={}", nRequestID);
                return;
            }

            if(pOrder)
            {
                PLOUTUS_LOGD("[ctp] Contract {} OrderSysId {} OrderStatus {} OrderSubmitStatus {} Direction {} " 
                    "LimitPrice {} VolumeTotalOriginal {} VolumeTotal {} VolumeTraded {} OrderRef {} ExchangeID {}",
                    pOrder->InstrumentID, pOrder->OrderSysID, pOrder->OrderStatus, pOrder->OrderSubmitStatus, pOrder->Direction,
                    pOrder->LimitPrice, pOrder->VolumeTotalOriginal, pOrder->VolumeTotal, pOrder->VolumeTraded, pOrder->OrderRef, pOrder->ExchangeID);

                auto data = placeorder_data->add_info();
                data->set_contract(pOrder->InstrumentID);
                data->set_target_px(pOrder->LimitPrice);
                signed sign = (pOrder->Direction == THOST_FTDC_D_Buy ? 1 : -1);
                data->set_target_vo(sign * pOrder->VolumeTotalOriginal);
                data->set_filled_volume(sign * pOrder->VolumeTraded);
                data->set_remain_volume(sign * pOrder->VolumeTotal);
                data->set_cancel_volume(sign * (pOrder->VolumeTotalOriginal - pOrder->VolumeTraded - pOrder->VolumeTotal));
                data->set_local_id(do_get_local_id(pOrder->OrderRef));
                data->set_exchange_id(pOrder->OrderSysID);
                data->set_broker_session(session_key(pOrder->TradingDay, pOrder->FrontID, pOrder->SessionID));
                data->set_done(!ctp_order_working(*pOrder));
                // 在途的记下交易所代码，供按 OrderSysID 撤单（EXT_ABT）
                track_external_order(*pOrder, data->done());
            }
            else
            {
                PLOUTUS_LOGD("[ctp][query] OnRspQryOrder empty result");
            }

            complete_ctp_query("QryOrder", nRequestID, pRspInfo, bIsLast);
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

        // CTP 的 TradingDay：夜盘登录给的是下一个交易日（周五夜盘是下周一）
        std::string do_login_trading_day(const CThostFtdcRspUserLoginField& rsp) const override
        {
            return std::string(rsp.TradingDay);
        }

        void stamp_order_session(order_result_t& report) override
        {
            const auto login = login_response();
            report.set_broker_session(session_key(login.TradingDay, login.FrontID, login.SessionID));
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
                const auto it = own_cancel_targets_.find(tracked.local_id());
                if (it != own_cancel_targets_.end()) known_exchange = it->second.exchange;
            }
            return ctp::trade_matches_order(trade.OrderSysID, trade.ExchangeID, tracked.exchange_id(), known_exchange);
        }

        bool on_recovery_order(int id, const CThostFtdcOrderField* row, const CThostFtdcRspInfoField* error, bool last)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            auto it = recovery_queries_.find(id);
            if (it == recovery_queries_.end()) return false;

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

            if (!last) return true;

            if (query.order && query.order->VolumeTraded > 0 && query.order->OrderSysID[0] && query.order->ExchangeID[0])
            {
                query.awaiting_trades = true;
                return true;
            }

            auto completed = std::move(query);
            recovery_queries_.erase(it);
            lock.unlock();
            auto receptor = completed.receptor.lock();
            if (receptor && completed.order && completed.order->VolumeTraded == 0) replay_order_report(*completed.order, receptor);
            return true;
        }

        void OnRspQryTrade(CThostFtdcTradeField* row, CThostFtdcRspInfoField* error, int id, bool last) override
        {
            std::unique_lock<std::mutex> lock(mutex_);
            auto it = recovery_queries_.find(id);
            if (it == recovery_queries_.end() || !it->second.order) return;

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

            if (!last) return;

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
            else if (receptor)
            {
                 PLOUTUS_LOGW("[ctp][reconcile] trade volume mismatch request_id={} expected={} got={}", id, completed.order->VolumeTraded, volume);
            }
        }

        virtual int do_query_action_with_id(query_order_t& query, CThostFtdcTraderApi* api, int id) override final
        {
            if(query.kind() == query_order_t::DEPTH)
            {
                CThostFtdcQryDepthMarketDataField order = {};
                strcpy_s(order.InstrumentID, query.contract().c_str());
                return api->ReqQryDepthMarketData(&order, id);
            }

            if(query.kind() == query_order_t::INSTR)
            {
                CThostFtdcQryInstrumentField order = {};
                return api->ReqQryInstrument(&order, id);
            }

            if(query.kind() == query_order_t::COMMISS)
            {
                CThostFtdcQryInstrumentCommissionRateField order = {};
                strcpy_s(order.BrokerID, broker_.c_str());
                strcpy_s(order.InvestorID, user_.c_str());
                strcpy_s(order.InstrumentID, query.contract().c_str());
                return api->ReqQryInstrumentCommissionRate(&order, id);
            }

            if(query.kind() == query_order_t::POSITION)
            {
                CThostFtdcQryInvestorPositionField order = {};
                strcpy_s(order.InvestorID, user_.c_str());
                strcpy_s(order.BrokerID, broker_.c_str());
                return api->ReqQryInvestorPosition(&order, id);
            }

            if(query.kind() == query_order_t::CUSTOMERCAPITAL)
            {
                CThostFtdcQryTradingAccountField order = {};
                strcpy_s(order.InvestorID, user_.c_str());
                strcpy_s(order.BrokerID, broker_.c_str());
                return api->ReqQryTradingAccount(&order, id);
            }

            if(query.kind() == query_order_t::PLACEORDER)
            {
                CThostFtdcQryOrderField order = {};
                strcpy_s(order.InvestorID, user_.c_str());
                strcpy_s(order.BrokerID, broker_.c_str());
                return api->ReqQryOrder(&order, id);
            }

            PLOUTUS_LOGW("[ctp][query] unsupported kind={} id={}", static_cast<int>(query.kind()), id);
            return -1;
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

            std::lock_guard<std::mutex> lock(mutex_);
            const auto own = own_cancel_targets_.find(from.local_id());
            if (own != own_cancel_targets_.end() && own->second.order_sys_id == from.exchange_id())
            {
                strcpy_s(to.ExchangeID, own->second.exchange.c_str());
                strcpy_s(to.OrderSysID, from.exchange_id().c_str());
                to.ActionFlag = THOST_FTDC_AF_Delete;
                return;
            }

            const auto code = external_exchange_codes_.find(from.exchange_id());
            if (code != external_exchange_codes_.end())
            {
                // OrderRef 只在原会话内有意义：清空，避免撤单应答撞上本会话同号的订单
                to.OrderRef[0] = '\0';
                strcpy_s(to.ExchangeID, code->second.c_str());
                strcpy_s(to.OrderSysID, from.exchange_id().c_str());
                to.ActionFlag = THOST_FTDC_AF_Delete;
                return;
            }

            PLOUTUS_LOGW("[ctp] unknown order in this session local_id={} exch_id={}", from.local_id(), from.exchange_id());
        }

        virtual std::string do_proto2td_order(const place_order_t& from, CThostFtdcInputOrderField& to) override final
        {
            const double ZERO = 0.0;
            strcpy_s(to.InstrumentID, from.contract().c_str());
            to.OrderPriceType = THOST_FTDC_OPT_LimitPrice;
            to.Direction = do_proto2td_direction(from, THOST_FTDC_D_Buy, THOST_FTDC_D_Sell);
            to.CombOffsetFlag[0] = do_proto2td_offsetflag(from, THOST_FTDC_OF_Open, THOST_FTDC_OF_Close, THOST_FTDC_OF_CloseToday, THOST_FTDC_OF_CloseYesterday);
            to.CombHedgeFlag[0]  = THOST_FTDC_HF_Speculation;
            to.LimitPrice = from.price();
            to.VolumeTotalOriginal = std::abs(from.volume());
            to.TimeCondition = do_proto2td_timecond(from, THOST_FTDC_TC_IOC, THOST_FTDC_TC_GFD);
            to.VolumeCondition = THOST_FTDC_VC_AV;
            to.MinVolume = ZERO;
            to.ContingentCondition = THOST_FTDC_CC_Immediately;
            to.StopPrice = ZERO;
            to.ForceCloseReason = THOST_FTDC_FCC_NotForceClose;
            to.IsAutoSuspend = 0;

            // 只在模板的 plc_mutex_ 内调用，last_ref_ 不另加锁
            uint64_t ref = 0;
            if (from.has_td_ref())
            {
                ref = from.td_ref();
                // CTP 要求同一会话内 OrderRef 递增：预取到发出之间别的发单方先发了更大的号，或者重新登录换了会话，发出去也会被拒
                if (ref <= last_ref_ || ref < session_first_ref_.load(std::memory_order_acquire))
                {
                    PLOUTUS_LOGE("[ctp][place_order] reserved order_ref={} out of order last_sent={} session_first={}", ref, last_ref_, session_first_ref_.load(std::memory_order_relaxed));
                    throw std::runtime_error("reserved order ref out of order");
                }
            }
            else
            {
                //ref = id_++;
                PLOUTUS_LOGE("[ctp][place_order] place_order without reserved td_ref");
                throw std::runtime_error("place_order requires reserved td_ref");
            }
            last_ref_ = ref;

            const std::string order_ref = format_order_ref(ref);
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
            if (!exchange[0] || !system_id[0] || !result.exchange_id().empty() || result.done() || result.cancel_volume() != 0) return false;

            std::lock_guard<std::mutex> lock(mutex_);
            own_cancel_targets_[result.local_id()] = cancel_target_t{ exchange, system_id };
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
        
            result.set_local_id(do_get_local_id(order.OrderRef));
            result.set_exchange_id(order.OrderSysID);
            result.set_contract(order.InstrumentID);
            result.set_broker_session(session_key(order.TradingDay, order.FrontID, order.SessionID));
            signed sign = order.Direction == THOST_FTDC_D_Buy ? 1 : -1;
            result.set_target_vo(sign * order.VolumeTotalOriginal);
            result.set_target_px(order.LimitPrice);
            result.set_filled_volume(sign * order.VolumeTraded);
            result.set_remain_volume(sign * order.VolumeTotal);
            result.set_cancel_volume(sign * (order.VolumeTotalOriginal - order.VolumeTraded - order.VolumeTotal));

            result.set_done(!ctp_order_working(order));
            // 在途的记下交易所代码，供按 OrderSysID 撤单（EXT_ABT）；终态时清掉
            track_external_order(order, result.done());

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

    public:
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
                phost_->ReqSettlementInfoConfirm(&req, next_request_id());
                // 重连后新会话的 MaxOrderRef 可能小于本进程已用过的值；只增不减，避免 Td 单号与仍在挂的旧单重复。
                // 单号起点和会话一起换，reserve_order_ref 取到的号和会话总是同一次登录的
                const uint64_t next = std::strtoull(pRspUserLogin->MaxOrderRef, nullptr, 10) + 1;
                std::unique_lock<std::mutex> lock(ref_mutex_);
                uint64_t current = id_.load();
                while (current < next && !id_.compare_exchange_weak(current, next))
                {
                }
                session_first_ref_.store(id_.load(), std::memory_order_release);
                session_key_ = session_key(pRspUserLogin->TradingDay, pRspUserLogin->FrontID, pRspUserLogin->SessionID);
                lock.unlock();
                PLOUTUS_LOGI("[ctp] login max_order_ref={}", id_.load());
            }

            _imp_t::OnRspUserLogin(pRspUserLogin, pRspInfo, nRequestID, bIsLast);
        }

    private:
        std::string user_;
        std::string appid_;
        std::string broker_;
        std::string authcode_;
        std::atomic<uint64_t> id_{0};
        // 以下是发单前预取 OrderRef（reserve_order_ref）用的
        std::mutex ref_mutex_;                          // 护 session_key_，以及登录时 id_ 与会话一起换
        std::string session_key_;                       // 最近一次登录的会话（交易日/FrontID/SessionID）；空 = 还没登录成功过
        std::atomic<uint64_t> session_first_ref_{0};    // 本次登录会话的第一个 OrderRef；预取的号比它小说明是上个会话取的
        uint64_t last_ref_ = 0;                         // 最近发出的 OrderRef；空 = 本会话还没发出，只在 do_proto2td_order（plc_mutex_ 内）读写
        // 适配器自己的锁（模板的锁是私有的）：护撤单标识和恢复查询
        std::mutex mutex_;

        struct cancel_target_t
        {
            std::string exchange;       // 交易所代码
            std::string order_sys_id;   // 交易所委托编号
        };
        // 本会话在途委托：local_id → 撤单标识。委托离开模板的在途跟踪时清掉（do_forget_order）
        std::unordered_map<uint64_t, cancel_target_t> own_cancel_targets_;
        // 按 OrderSysID 可撤的交易所委托：→ 交易所代码，
        // 本会话和外部会话 / 上次运行的委托都记在这里，供 EXT_ABT按 OrderSysID 撤单;
        // 回报或查询显示已终结时清掉
        std::unordered_map<std::string, std::string> external_exchange_codes_;

        static bool ctp_order_working(const CThostFtdcOrderField& order)
        {
            return order.OrderSubmitStatus == THOST_FTDC_OSS_Accepted
                && (order.OrderStatus == THOST_FTDC_OST_PartTradedQueueing || order.OrderStatus == THOST_FTDC_OST_NoTradeQueueing);
        }

        void track_external_order(const CThostFtdcOrderField& order, bool done)
        {
            if (!order.OrderSysID[0] || !order.ExchangeID[0]) return;

            std::lock_guard<std::mutex> lock(mutex_);
            if (done)
                external_exchange_codes_.erase(order.OrderSysID);
            else
                external_exchange_codes_[order.OrderSysID] = order.ExchangeID;
        }

        void do_forget_order(uint64_t local_id) override
        {
            std::lock_guard<std::mutex> lock(mutex_);
            own_cancel_targets_.erase(local_id);
        }

        // 查询应答收尾：最后一包带错误码时记下柜台的错误信息，再交给模板交付
        void complete_ctp_query(const char* name, int request_id, const CThostFtdcRspInfoField* info, bool last)
        {
            const int error_id = info ? info->ErrorID : 0;
            if (last && error_id != 0)
            {
                PLOUTUS_LOGW("[ctp][query] {} failed error_id={} error_msg={}", name, error_id, ploutus::utils::gbk_to_utf8(info->ErrorMsg));
            }
            complete_query(request_id, last, error_id);
        }

        // OrderRef：右对齐、空格补足 12 位的十进制序号。与 do_get_local_id 成对
        static std::string format_order_ref(const uint64_t id)
        {
            //TODO 考虑std::snprintf()
            std::ostringstream oss;
            oss << std::setfill(' ')
                << std::setw(sizeof(TThostFtdcOrderRefType) - 1)
                << id;
            return oss.str();
        }

        // OrderRef → local_id。其他终端的 OrderRef 不一定是数字：解析不出时为 0，不抛异常
        uint64_t do_get_local_id(const std::string& order_ref) override
        {
            return std::strtoull(order_ref.c_str(), nullptr, 10);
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

bool td_exchange_t::reserve_order_ref(uint64_t& td_id, std::string& session)
{
    return impl_->reserve_order_ref(td_id, session);
}

void td_exchange_t::send(msg_t& req, std::shared_ptr<receptor_i> receptor)
{
    impl_->send(req, receptor);
}

td_exchange_t::td_exchange_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password)
  : td_exchange_t(ip, broker, user, password, std::string(), std::string(), std::string())
{
}

td_exchange_t::td_exchange_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password, const std::string& appid, const std::string& authcode)
  : td_exchange_t(ip, broker, user, password, appid, authcode, std::string())
{
}

td_exchange_t::td_exchange_t(const std::string& ip,
    const std::string& broker,
    const std::string& user,
    const std::string& password,
    const std::string& appid,
    const std::string& authcode,
    const std::string& flow_dir)
      : impl_(std::make_unique<exchange_imp_t>(ip, broker, user, password, appid, authcode, flow_dir))
{
    impl_->run();
}

td_exchange_t::td_exchange_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password, CThostFtdcTraderApi* api)
  : impl_(std::make_unique<exchange_imp_t>(ip, broker, user, password, api))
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

