/*
 * Copyrights (c) 2017 Zhenyu Wu
 * All rights reserved.
 */
#include "td_exchange_t.h"
#include "DFITCTraderApi.h"
#include <ploutus/exchange/ftdc/td_exchange_imp_t.h>
#include <sstream>
#include <string>
#include <cmath>
#include <atomic>
#include <unordered_map>

using namespace ploutus::exchange::ftdc;
using namespace DFITCXSPEEDAPI;
using namespace dfitc;

namespace
{
    struct login_field_t
    {
        DFITCAccountIDType                  BrokerID;
        DFITCAccountIDType                  UserID;
        DFITCPasswdType                     Password;
    };
    struct rsp_info_t
    {
        int ErrorID;
        char ErrorMsg[128];
    };
    struct order_ex_t: public DFITCInsertOrderField
    {
        long spdOrderID;
    };
    struct trade_t
    {
        enum
        {
            EXE,
            CXL
        } type;
        union
        {
            DFITCMatchRtnField *exe;
            DFITCOrderCanceledRtnField *cxl;
        };
    };

    struct order_reject_t
    {
        long localOrderID;
    };
}
namespace ploutus
{
    namespace exchange
    {
        namespace ftdc
        {
            template <>
            struct order_traits<DFITCCancelOrderField>
            {
                static void from_login(DFITCCancelOrderField & order, const login_field_t &login)
                {
                    strcpy(order.accountID, login.UserID);
                }
            };
            template <>
            struct order_traits<order_ex_t>
            {
                static void from_login(order_ex_t & order, const login_field_t &login)
                {
                    strcpy(order.accountID, login.UserID);
                }
            };
        }
    }
   
}
namespace
{
    class td_api_t
    {
        public:
            td_api_t()
                : phost_(DFITCTraderApi::CreateDFITCTraderApi()),
                req_id_(0)
            {
            }
            ~td_api_t()
            {
                phost_->Release();
            }
            void SubscribePrivateTopic(DFITC_TE_RESUME_TYPE tert)
            {
                phost_->SubscribePrivateTopic(tert);
            }
            void SubscribePublicTopic(DFITC_TE_RESUME_TYPE)
            {
            }
            int ReqOrderInsert(struct order_ex_t * pInsertOrderData, int)
            {
                pInsertOrderData->lRequestID = req_id_++;
                return phost_->ReqInsertOrder(pInsertOrderData);
            }
            int ReqOrderAction(struct DFITCCancelOrderField * pCancelOrderData, int)
            {
                pCancelOrderData->lRequestID = req_id_++;
                return phost_->ReqCancelOrder(pCancelOrderData);
            }
            void Release()
            {
                delete this;
            }
            void Init()
            {
                phost_->Init(front_addr_, spi_);
            }
            void RegisterFront(char *pszFrontAddress)
            {
                front_addr_ = pszFrontAddress;
            }
            void RegisterSpi(DFITCTraderSpi *pSpi)
            {
                spi_ = pSpi;
            }
            int ReqUserLogin(login_field_t *pReqUserLoginField, int)
            {
                DFITCUserLoginField login = {};
                login.lRequestID = req_id_++;
                strcpy_s(login.accountID, pReqUserLoginField->UserID);
                strcpy_s(login.passwd, pReqUserLoginField->Password);
                return phost_->ReqUserLogin(&login);
            }
        private:
            DFITCTraderApi * phost_;
            DFITCTraderSpi * spi_;
            char * front_addr_;
            std::atomic<long> req_id_;
    };

    class td_spi_t: public DFITCTraderSpi
    {
        public:
            virtual void OnRspOrderAction(
                    DFITCCancelOrderField *pInputAction,
                    rsp_info_t *pRspInfo,
                    int nRequestID,
                    bool bIsLast) = 0;

            virtual void OnRspOrderInsert(
                    order_ex_t *pInputAction,
                    rsp_info_t *pRspInfo,
                    int nRequestID,
                    bool bIsLast) = 0;

            virtual void OnRspUserLogin(
                    DFITCUserLoginInfoRtnField *pRspUserLogin,
                    rsp_info_t *pRspInfo,
                    int nRequestID,
                    bool bIsLast) = 0;

            virtual void OnRtnTrade(trade_t *pTrade) = 0;

            virtual void OnRtnOrder(order_reject_t *pTrade) = 0;
            virtual void OnFrontConnected() = 0;
            virtual void OnRspCancelOrder(
                    struct DFITCOrderRspDataRtnField * pRspOrderCancel,
                    struct DFITCErrorRtnField * pErrorInfo)
            {
                if(pErrorInfo)
                {
                    logger_t::verbose("<OnRspCancelOrder>Reject. requestID {} sessionID {} accountID {} "
                        "nErrorID {} spdOrderID {} localOrderID {} errorMsg {} instrumentID {} ",
                        pErrorInfo->requestID, pErrorInfo->sessionID, pErrorInfo->accountID, pErrorInfo->nErrorID,
                        pErrorInfo->spdOrderID, pErrorInfo->localOrderID, pErrorInfo->errorMsg, pErrorInfo->instrumentID);
                    rsp_info_t rsp{-1, ""};
                    OnRspOrderAction(nullptr, &rsp, 0, true);
                }
            }

            virtual void OnRspInsertOrder(
                    struct DFITCOrderRspDataRtnField * pRspOrder,
                    struct DFITCErrorRtnField * pErrorInfo)
            {
                order_ex_t order = {};
                if(pErrorInfo)
                {
                     logger_t::verbose("<OnRspInsertOrder>Faied. requestID {} sessionID {} accountID {} "
                        "nErrorID {} spdOrderID {} localOrderID {} errorMsg {} instrumentID {} ",
                        pErrorInfo->requestID, pErrorInfo->sessionID, pErrorInfo->accountID, pErrorInfo->nErrorID,
                        pErrorInfo->spdOrderID, pErrorInfo->localOrderID, pErrorInfo->errorMsg, pErrorInfo->instrumentID);
                    order.localOrderID = pRspOrder->localOrderID;
                    rsp_info_t rsp{-1, ""};
                    OnRspOrderInsert(&order, &rsp, 0, true);
                }
                else
                {
                    logger_t::verbose("<OnRspInsertOrder>Succeed. localOrderID {} spdOrderID {} orderStatus {} "
                        "lRequestID {} fee {} margin {} accountID {} instrumentID {} sessionID {} exchangeID {} buySellType {} "
                        "openCloseType {} instrumentType {} speculator {} insertPrice {} profitLossPrice {} minMatchAmount {}  "
                        "orderAmount {} insertType {} orderType {} orderProperty {} clientID {} ", pRspOrder->localOrderID, 
                        pRspOrder->spdOrderID, pRspOrder->orderStatus, pRspOrder->lRequestID, pRspOrder->fee, pRspOrder->margin,
                        pRspOrder->accountID, pRspOrder->instrumentID, pRspOrder->sessionID, pRspOrder->exchangeID, pRspOrder->buySellType,
                        pRspOrder->openCloseType, pRspOrder->instrumentType, pRspOrder->speculator, pRspOrder->insertPrice, pRspOrder->profitLossPrice,
                        pRspOrder->minMatchAmount, pRspOrder->orderAmount, pRspOrder->insertType, pRspOrder->orderType, pRspOrder->orderProperty,
                        pRspOrder->clientID);
                    order.localOrderID = pRspOrder->localOrderID;
                    order.spdOrderID = pRspOrder->spdOrderID;
                    rsp_info_t rsp{0, ""};
                    OnRspOrderInsert(&order, &rsp, 0, true);
                }
            }
            virtual void OnRspUserLogin(
                    struct DFITCUserLoginInfoRtnField * pRspUserLogin,
                    struct DFITCErrorRtnField * pErrorInfo)
            {
                if (pErrorInfo)
                {
                    logger_t::verbose("<OnRspUserLogin> login failed. nErrorID {} errorMsg {} ",pErrorInfo->nErrorID, pErrorInfo->errorMsg);
                    rsp_info_t rsp{-1, ""};
                    OnRspUserLogin(pRspUserLogin, &rsp, 0, true);
                }
                else
                {
                    logger_t::verbose("<OnRspUserLogin> login Succeed. nErrorID {} errorMsg {} sessionID {} ",pRspUserLogin->nErrorID, 
                        pRspUserLogin->errorMsg, pRspUserLogin->sessionID);
                    rsp_info_t rsp{0, ""};
                    OnRspUserLogin(pRspUserLogin,  &rsp, 0, true);
                }
            }
            virtual void OnRtnCancelOrder(struct DFITCOrderCanceledRtnField * pRtnCancelOrderData)
            {
                logger_t::verbose("<OnRtnCancelOrder>localOrderID {} OrderSysID {} instrumentID {} "
                      "insertPrice {} buySellType {} openCloseType {} cancelAmount {} "
                      "spdOrderID {} speculator {} exchangeID {} canceledTime {}  sessionID {} orderStatus {} "
                      "instrumentType {} accountID {} orderAmount {} margin {} fee {} customCategory {} "
                      "profitLossPrice {} minMatchAmount {} insertType {} clientID {} statusMsg {} "
                      "orderProperty {}", pRtnCancelOrderData->localOrderID, pRtnCancelOrderData->OrderSysID, 
                      pRtnCancelOrderData->instrumentID, pRtnCancelOrderData->insertPrice, pRtnCancelOrderData->buySellType, 
                      pRtnCancelOrderData->openCloseType, pRtnCancelOrderData->cancelAmount, pRtnCancelOrderData->spdOrderID,
                      pRtnCancelOrderData->speculator, pRtnCancelOrderData->exchangeID, pRtnCancelOrderData->canceledTime, 
                      pRtnCancelOrderData->sessionID, pRtnCancelOrderData->orderStatus, pRtnCancelOrderData->instrumentType, 
                      pRtnCancelOrderData->accountID, pRtnCancelOrderData->orderAmount, pRtnCancelOrderData->margin, 
                      pRtnCancelOrderData->fee, pRtnCancelOrderData->customCategory, pRtnCancelOrderData->profitLossPrice, 
                      pRtnCancelOrderData->minMatchAmount, pRtnCancelOrderData->insertType, pRtnCancelOrderData->clientID, 
                      pRtnCancelOrderData->statusMsg, pRtnCancelOrderData->orderProperty);
                trade_t trade;
                trade.type = trade_t::CXL;
                trade.cxl = pRtnCancelOrderData;
                OnRtnTrade(&trade);
            }  
            virtual void OnRtnMatchedInfo(
                    struct DFITCMatchRtnField * pRtnMatchData)
            {
                logger_t::verbose("<OnRtnMatchedInfo>localOrderID {} OrderSysID {} matchID {} instrumentID {} "
                      "buySellType {} openCloseType {} matchedPrice {} orderAmount {} matchedAmount {} matchedTime {} "
                      "insertPrice {} spdOrderID {} matchType {} speculator {} exchangeID {} fee {} sessionID {} "
                      "instrumentType {} accountID {} orderStatus {} margin {} frozenCapita {} adjustmentInfo {} "
                      "customCategory {} turnover {} orderType {} insertType {} clientID {} dateCloseProfitLoss {} "
                      "remainingAmount {}", pRtnMatchData->localOrderID, pRtnMatchData->OrderSysID, pRtnMatchData->matchID, 
                      pRtnMatchData->instrumentID, pRtnMatchData->buySellType, pRtnMatchData->openCloseType, 
                      pRtnMatchData->matchedPrice, pRtnMatchData->orderAmount, pRtnMatchData->matchedAmount, 
                      pRtnMatchData->matchedTime, pRtnMatchData->insertPrice, pRtnMatchData->spdOrderID, pRtnMatchData->matchType, 
                      pRtnMatchData->speculator,  pRtnMatchData->exchangeID, pRtnMatchData->fee, pRtnMatchData->sessionID, 
                      pRtnMatchData->instrumentType, pRtnMatchData->accountID, pRtnMatchData->orderStatus, 
                      pRtnMatchData->margin, pRtnMatchData->frozenCapita, pRtnMatchData->adjustmentInfo, 
                      pRtnMatchData->customCategory, pRtnMatchData->turnover, pRtnMatchData->orderType, 
                      pRtnMatchData->insertType, pRtnMatchData->clientID, pRtnMatchData->dateCloseProfitLoss,
                      pRtnMatchData->remainingAmount);
                trade_t trade;
                trade.type = trade_t::EXE;
                trade.exe = pRtnMatchData;
                OnRtnTrade(&trade);
            }
    };
    typedef td_exchange_imp_t<
        td_api_t,
        td_spi_t,
        login_field_t,
        DFITCUserLoginInfoRtnField,
        order_ex_t,
        DFITCCancelOrderField,
        order_reject_t,
        trade_t,
        rsp_info_t> _imp_t;
}

class td_exchange_t::exchange_imp_t : private _imp_t
{
   public:
      exchange_imp_t(
            const string & ip,
            const string & broker,
            const string & user,
            const string & password)
          : _imp_t(
                  ip,
                  broker,
                  user,
                  password,
                  DFITC_TERT_QUICK,
                  new td_api_t,
                  false)
      {
      }
      using _imp_t::send;
      using _imp_t::run;
    private:
        static string _to_hexstr(uint64_t num)
        {
            std::stringstream stream;
            stream << std::hex << num;
            return stream.str();
        }
        virtual void do_proto2td_action(
                const DFITCUserLoginInfoRtnField & login,
                const cancel_order_t & from,
                DFITCCancelOrderField &to) override final
        {
            to.localOrderID = from.local_id();
            to.spdOrderID = std::stol(from.exchange_id());
            {
                std::unique_lock<std::mutex> lock(mutex_);
                strcpy(to.instrumentID, id_contract[from.local_id()].c_str());
            }
        }
        virtual string do_proto2td_order(
            const place_order_t & from,
            order_ex_t & to) override final
        {
            to.buySellType = from.volume() > 0 ? DFITC_SPD_BUY : DFITC_SPD_SELL;
            strcpy(to.instrumentID, from.contract().c_str());
            to.insertPrice = from.price();
            to.orderAmount = std::abs(from.volume());
            to.openCloseType = do_proto2td_offsetflag(
                from,
                DFITC_SPD_OPEN,
                DFITC_SPD_CLOSE,
                DFITC_SPD_CLOSETODAY,
                DFITC_SPD_CLOSE);
            to.speculator = DFITC_SPD_SPECULATOR;
            to.insertType = DFITC_BASIC_ORDER;
            to.orderType = DFITC_LIMITORDER;
            to.orderProperty  = do_proto2td_timecond(
                from, DFITC_SP_FAK, DFITC_SP_NON);
                to.instrumentType = DFITC_COMM_TYPE;
                to.localOrderID = calendar_time_t::local_time().nano_since_epoch();
            {
                std::unique_lock<std::mutex> lock(mutex_);
                id_contract[to.localOrderID] = from.contract();
            }
            return _to_hexstr(to.localOrderID);
        }
        virtual string do_get_exch_order_id(
            const order_reject_t & order) override final
        {
            return _to_hexstr(order.spdOrderID);
        }
        virtual string do_get_td_place_id(
            const order_ex_t & order) override final
        {
            return _to_hexstr(order.localOrderID);
        }
        virtual string do_get_td_trade_id(
            const trade_t & trade) override final
        {
            return trade.type == trade_t::EXE
                ? _to_hexstr(trade.exe->localOrderID)
                : _to_hexstr(trade.cxl->localOrderID);
        }
        virtual string do_get_td_order_id(
            const order_reject_t & order) override final
        {
            return _to_hexstr(order.localOrderID);
        }
        virtual bool do_td2proto_result(
            const order_ex_t & order,
            const rsp_info_t & resp,
            order_result_t & result) override final
        {
            if(resp.ErrorID != 0)
            {
                result.set_cancel_volume(result.remain_volume());
                result.set_remain_volume(0);
                return true;
            }
            result.set_exchange_id(std::to_string(order.spdOrderID));
            return true;
        }
        virtual bool do_td2proto_result(
            const trade_t & trade,
            order_result_t & result) override final
        {
            if (result.done())
            {
                return false;
            }
            int64_t current = 0;
            if (trade.type == trade_t::EXE)
            {
                result.set_status(order_result_t::PARTIAL);
                current =
                    result.remain_volume() > 0 ? (int64_t)trade.exe->matchedAmount : -1 * (int64_t)trade.exe->matchedAmount;
                result.set_price(trade.exe->matchedPrice);
                result.set_filled_volume(current + result.filled_volume());
                result.set_volume(current);
                result.set_cancel(0);
            }
            else
            {
                current =
                    result.remain_volume() > 0 ? (int64_t)trade.cxl->cancelAmount : -1 * (int64_t)trade.cxl->cancelAmount;
                result.set_cancel_volume(current + result.cancel_volume());
                result.set_volume(0);
                result.set_cancel(current);
            }
            result.set_remain_volume(result.remain_volume() - current);
          
            logger_t::verbose("[DFITCXSPEED]: current {} remain {} filled {} cancel {}",
                              current, result.remain_volume(), result.filled_volume(), result.cancel_volume());
            if (result.remain_volume() != 0)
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

        virtual bool do_td2proto_result(
            const order_reject_t & order,
            order_result_t & result) override final
        {
            result.set_cancel_volume(result.remain_volume());
            result.set_remain_volume(0);
            result.set_status(order_result_t::REJECT);
            result.set_done(true);
            return true;
        }
        private:
            std::unordered_map<long, std::string> id_contract;
            std::mutex mutex_;  
      
};

void td_exchange_t::send(msg_t & req, shared_ptr<receptor_i> recptor)
{
   return impl_->send(req, recptor);
}

td_exchange_t::td_exchange_t(
      const string & ip,
      const string & broker,
      const string & user,
      const string & password):
   impl_(new exchange_imp_t(ip, broker, user, password))
{
   impl_->run();
}

td_exchange_t::~td_exchange_t()
{
}
