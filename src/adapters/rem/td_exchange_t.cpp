/*
 * 2026 Hvate
 * All rights reserved.
 */

#include "td_exchange_t.h"
#include "EesTraderApi.h"
#include <ploutus/exchange/ftdc/td_exchange_imp_t.h>

#include <mutex>
#include <math.h>
#include <sstream>
#include <utility>

using namespace rem;
using namespace ploutus::exchange::ftdc;

namespace ploutus
{
    namespace exchange
    {
        namespace ftdc
        {
            struct order_ex_t : public EES_EnterOrderField
            {
                EES_MarketOrderId m_MarketOrderId;
            };

            template<>
            struct order_traits<order_ex_t>
            {
                template <typename login_t>
                static void from_login(order_ex_t & order, const login_t &login)
                {
                }
            };

            template<>
            struct order_traits<EES_CancelOrder>
            {
                template <typename login_t>
                static void from_login(EES_CancelOrder & order, const login_t &login)
                {
                }
            };
        }
    }
}
namespace
{
    std::string rem_uint_date(unsigned int d)
    {
        return d ? std::to_string(d) : std::string();
    }

    int rem_order_sign(EES_SideType side)
    {
        return (side % 2 == 1) ? 1 : -1;
    }

    bool rem_order_done(EES_OrderStatus status)
    {
        return (status & EES_OrderStatus_closed) != 0;
    }

    struct login_field_t
    {
        char BrokerID[64];
        char UserID[64];
        char Password[64];
    };

    class td_api_t
    {
        public:
            td_api_t(const std::string & exchange, const std::string &broker, const std::string &appid, const std::string &authcode)
                : phost_(CreateEESTraderApi())
            {
                strcpy(appid_, appid.c_str());
                strcpy(authcode_, authcode.c_str());
                getIpAndPortFromAddr(broker.c_str(), qIp_, &qPort_);
                if (exchange=="sh")
                {
                    market_ = EES_ExchangeID_sh_cs;
                }
                else if (exchange=="sz")
                {
                    market_ = EES_ExchangeID_sz_cs;
                }
                else if (exchange=="cffex")
                {
                    market_ = EES_ExchangeID_cffex;
                }
                else if (exchange=="shfe")
                {
                    market_ = EES_ExchangeID_shfe;
                }
                else if (exchange=="dce")
                {
                    market_ = EES_ExchangeID_dce;
                }
                else if (exchange=="zce")
                {
                    market_ = EES_ExchangeID_zcze;
                }
                else
                {
                    PLOUTUS_LOGE("UNKOWN Exchange: {}", exchange);
                    market_ = EES_ExchangeID_done_away;
                }
            }

            ~td_api_t()
            {
                phost_->DisConnServer();
                DestroyEESTraderApi(phost_);
            }

            void SubscribePrivateTopic(int tert)
            {
            }

            void SubscribePublicTopic(int tert)
            {
            }

            int ReqOrderInsert(order_ex_t * pInsertOrderData, int)
            {
                PLOUTUS_LOGD("[REM] ReqOrderInsert");
                pInsertOrderData->m_Exchange = market_;
                return phost_->EnterOrder(pInsertOrderData);
            }

            int ReqOrderAction(EES_CancelOrder * pCancelOrderData, int)
            {
                PLOUTUS_LOGD("[REM] ReqOrderAction {} {}", pCancelOrderData->m_MarketOrderToken, pCancelOrderData->m_Account);
                return phost_->CancelOrder(pCancelOrderData);
            }

            void Release()
            {
                delete this;
            }

            void Init();
            void RegisterFront(char *pszFrontAddress)
            {
                PLOUTUS_LOGI("[REM] RegisterFront {}", pszFrontAddress);
                getIpAndPortFromAddr(pszFrontAddress, ip_, &port_);
               
            }

            void RegisterSpi(EESTraderEvent *pSpi)
            {
                spi_ = pSpi;
            }

            EES_ClientToken ReqMaxToken()
            {
                EES_ClientToken token;
                phost_->GetMaxToken(&token);
                PLOUTUS_LOGD("[REM] maxtoken {}", token);
                return token;
            }

            int  QueryAccountPosition(const char* accountId, int nReqId)
            {
                return phost_->QueryAccountPosition(accountId, nReqId);
            }

            int  QueryAccountTradeFee(const char* accountId)
            {
                return phost_->QueryAccountTradeFee(accountId);
            }

            int  QueryAccountBP(const char* accountId, int nReqId)
            {
                return phost_->QueryAccountBP(accountId, nReqId);
            }

            int QuerySymbolList()
            {
                return phost_->QuerySymbolList();
            }

            int QueryAccountOrder(const char* accountId)
            {
                return phost_->QueryAccountOrder(accountId);
            }

            int ReqUserLogin(login_field_t *pReqUserLoginField, int);

        private:
            EES_ExchangeID market_;
            EESTraderApi * phost_;
            EESTraderEvent * spi_;
            std::string ip_;
            char appid_[64];
            char authcode_[64];
            int port_;
            std::string qIp_;
            int qPort_;
            void getIpAndPortFromAddr(const char *pszFrontAddress, std::string &ip, int* port)
            {
                ip = pszFrontAddress;
                if (ip.substr(0, 6) == "tcp://")
                {
                    ip = ip.substr(6);
                }
                *port = 6001;
                auto pos = ip.find(':');
                if (pos != std::string::npos)
                {
                    *port = stoi(ip.substr(pos + 1));
                }

                ip = ip.substr(0, pos);
            }
    };

    struct loginrsp_field_t
    {
    };

    struct rsp_info_t
    {
        int ErrorID;
        char ErrorMsg[128];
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
            EES_OrderExecutionField *exe;
            EES_OrderCxled *cxl;
        };
    };

    class td_spi_t : public EESTraderEvent
    {
        public:
            virtual void OnRspOrderAction(
                    EES_CancelOrder *pInputAction,
                    rsp_info_t *pRspInfo,
                    int nRequestID,
                    bool bIsLast) = 0;
            virtual void OnRspOrderInsert(
                    order_ex_t *pInputAction,
                    rsp_info_t *pRspInfo,
                    int nRequestID,
                    bool bIsLast) = 0;
            virtual void OnRtnTrade(trade_t *pTrade) = 0;
            virtual void OnRtnOrder(EES_OrderMarketRejectField *pOrder) = 0;
            virtual void OnFrontConnected() = 0;
            virtual void OnRspUserLogin(
                    loginrsp_field_t *pRspUserLogin,
                    rsp_info_t *pRspInfo,
                    int nRequestID,
                    bool bIsLast) = 0;

            virtual void OnOrderAccept(EES_OrderAcceptField* pAccept)
            {
                if(pAccept->m_UserID != login_id)
                {
                    PLOUTUS_LOGD("[REM] OnOrderAccept here is not this id {} {}",pAccept->m_UserID, login_id);
                    return;
                }

                std::unique_lock<std::mutex> lock(mutex_);
                token_id.insert(std::unordered_map<EES_MarketToken,int>::value_type(pAccept->m_MarketOrderToken,login_id));
                PLOUTUS_LOGD("[REM] OnOrderAccept clientToken: {} "
                                  "marketToken: {} "
                                  "acceptTime: {} "
                                  "userid: {} "
                                  "account: {} "
                                  "exchange: {} "
                                  "symbol: {} "
                                  "secType: {} "
                                  "side: {} "
                                  "price: {} "
                                  "qty: {} "
                                  "sessionId: {} ",
                                  pAccept->m_ClientOrderToken,
                                  pAccept->m_MarketOrderToken,
                                  pAccept->m_AcceptTime,
                                  pAccept->m_UserID,
                                  pAccept->m_Account,
                                  int(pAccept->m_Exchange),
                                  pAccept->m_Symbol,
                                  int(pAccept->m_SecType),
                                  int(pAccept->m_Side),
                                  pAccept->m_Price,
                                  pAccept->m_Qty,
                                  int(pAccept->m_MarketSessionId));
                market2client_[pAccept->m_MarketOrderToken] = pAccept->m_ClientOrderToken;
            }

            virtual void OnOrderReject(EES_OrderRejectField* pReject )
            {
                if(pReject->m_Userid != login_id)
                {
                    PLOUTUS_LOGD("[REM] OnOrderReject here is not this id {} {}",pReject->m_Userid, login_id);
                    return;
                }
                PLOUTUS_LOGD("[REM] OnOrderReject userid:{} "
                                  "timestamp: {} "
                                  "clientToken: {} "
                                  "rejectedMan: {} "
                                  "reasonCode: {} "
                                  "grammerResult: {} "
                                  "riskResult: {} "
                                  "grammerResultText: {} "
                                  "riskResultText: {}",
                                  pReject->m_Userid,
                                  pReject->m_Timestamp,
                                  pReject->m_ClientOrderToken,
                                  int(pReject->m_RejectedMan),
                                  int(pReject->m_ReasonCode),
                                  pReject->m_GrammerResult,
                                  pReject->m_RiskResult,
                                  pReject->m_GrammerText,
                                  pReject->m_RiskText);
                order_ex_t order;
                order.m_ClientOrderToken = pReject->m_ClientOrderToken;
                order.m_CustomField = 0;
                rsp_info_t rsp{-1, ""};
                OnRspOrderInsert(&order, &rsp, 0, true);
            }

            virtual void OnOrderMarketAccept(EES_OrderMarketAcceptField* pAccept)
            {
                std::unique_lock<std::mutex> lock(mutex_);
                auto f = token_id.find(pAccept->m_MarketOrderToken);
                if(f == token_id.end())
                {
                    PLOUTUS_LOGD("[REM] OnOrderMarketAccept here is not this id {} {}", pAccept->m_MarketOrderToken, pAccept->m_MarketOrderId);
                    return;
                }
                PLOUTUS_LOGD("[REM] OnOrderMarketAccept accout: {} "
                                  "marketToken: {} "
                                  "orderId: {} "
                                  "marketTime: {} ",
                                  pAccept->m_Account,
                                  pAccept->m_MarketOrderToken,
                                  pAccept->m_MarketOrderId,
                                  pAccept->m_MarketTime);
                order_ex_t order;
                order.m_ClientOrderToken = market2client_[pAccept->m_MarketOrderToken];
                order.m_CustomField = pAccept->m_MarketOrderToken;
                memcpy(order.m_MarketOrderId, pAccept->m_MarketOrderId, sizeof(order.m_MarketOrderId));
                rsp_info_t rsp{0, ""};
                OnRspOrderInsert(&order, &rsp, 0, true);
            }

            virtual void OnOrderMarketReject(EES_OrderMarketRejectField* pReject)
            {
                std::unique_lock<std::mutex> lock(mutex_);
                auto f = token_id.find(pReject->m_MarketOrderToken);
                if(f == token_id.end())
                {
                    PLOUTUS_LOGD("[REM] OnOrderMarketReject here is not this id {} {}", pReject->m_MarketOrderToken,pReject->m_ReasonText);
                    return;
                }
                PLOUTUS_LOGD("[REM] OnOrderMarketReject account: {} "
                                  "marketToken:{} "
                                  "marketTime: {} "
                                  "clientToken: {} "
                                  "reason: {}",
                                  pReject->m_Account,
                                  pReject->m_MarketOrderToken,
                                  pReject->m_MarketTimestamp,
                                  market2client_[pReject->m_MarketOrderToken],
                                  pReject->m_ReasonText);
                                  
                order_ex_t order;
                order.m_ClientOrderToken = market2client_[pReject->m_MarketOrderToken];
                order.m_CustomField = pReject->m_MarketOrderToken;
                rsp_info_t rsp{-1, ""};
                OnRspOrderInsert(&order, &rsp, 0, true);
            }

            virtual void OnOrderExecution(EES_OrderExecutionField* pExec)
            {
                if(pExec->m_Userid != login_id)
                {
                    PLOUTUS_LOGD("[REM] OnOrderExecution here is not this id {} {}",pExec->m_Userid, login_id);
                    return;
                }
                PLOUTUS_LOGD("[REM] OnOrderExecution"
                                  "userid: {} "
                                  "timestamp: {} "
                                  "clientToken: {} "
                                  "marketToken: {} "
                                  "price: {} "
                                  "qty: {} "
                                  "executionId: {} "
                                  "marketExecId: {} ",
                                  pExec->m_Userid,
                                  pExec->m_Timestamp,
                                  pExec->m_ClientOrderToken,
                                  pExec->m_MarketOrderToken,
                                  pExec->m_Price,
                                  pExec->m_Quantity,
                                  pExec->m_ExecutionID,
                                  pExec->m_MarketExecID);
                trade_t trade;
                trade.type = trade_t::EXE;
                trade.exe = pExec;
                OnRtnTrade(&trade);
            }

            virtual void OnOrderCxled(EES_OrderCxled* pCxled)
            {
                if(pCxled->m_Userid != login_id)
                {
                    PLOUTUS_LOGD("[REM] OnOrderCxled here is not this id {} {}",pCxled->m_Userid, login_id);
                    return;
                }
                PLOUTUS_LOGD("[REM] OnOrderCxled"
                                  "userid: {} "
                                  "timestamp: {} "
                                  "clientToken: {} "
                                  "marketToken: {} "
                                  "m_Decrement: {} "
                                  "reason: {}",
                                  pCxled->m_Userid,
                                  pCxled->m_Timestamp,
                                  pCxled->m_ClientOrderToken,
                                  pCxled->m_MarketOrderToken,
                                  pCxled->m_Decrement,
                                  int(pCxled->m_Reason));
                trade_t trade;
                trade.type = trade_t::CXL;
                trade.cxl = pCxled;
                OnRtnTrade(&trade);
            }

            virtual void OnCxlOrderReject(EES_CxlOrderRej* pReject )
            {
                std::unique_lock<std::mutex> lock(mutex_);
                auto f = token_id.find(pReject->m_MarketOrderToken);
                if(f == token_id.end())
                {
                    PLOUTUS_LOGD("[REM] OnCxlOrderReject here is not this id {} {} {}", pReject->m_MarketOrderToken, pReject->m_ReasonCode, pReject->m_ReasonText);
                    return;
                }

                PLOUTUS_LOGD("[REM] OnCxlOrderReject");
                rsp_info_t rsp{-1, "rejected"};
                OnRspOrderAction(nullptr, &rsp, 0, true);
            }

            virtual void OnConnection(ERR_NO errNo, const char* pErrStr )
            {
                OnFrontConnected();
            }

            virtual void OnUserLogon(EES_LogonResponse* pLogon)
            {
                loginrsp_field_t field;
                rsp_info_t rsp{pLogon->m_Result, ""};
                login_id = pLogon->m_UserId;
                OnRspUserLogin(&field, &rsp, 0, true);
            }

        private:
            std::map<EES_MarketToken, EES_ClientToken> market2client_;
            int login_id;
            std::unordered_map<EES_MarketToken,int> token_id;
            std::mutex mutex_;
    };

    void td_api_t::Init()
    {
        PLOUTUS_LOGI("[REM] Init {} {} {} {}", ip_, port_, qIp_, qPort_);
        phost_->ConnServer(ip_.c_str(), port_, spi_, qIp_.c_str(), qPort_);
    }

    int td_api_t::ReqUserLogin(login_field_t *pReqUserLoginField, int nRequestID)
    {
        PLOUTUS_LOGI("[REM] ReqUserLogin {}, appid {}, authcode {}", pReqUserLoginField->UserID, appid_, authcode_);
        return phost_->UserLogon(pReqUserLoginField->UserID, pReqUserLoginField->Password, appid_, authcode_);
    }

    typedef td_exchange_imp_t<
        td_api_t,
        td_spi_t,
        login_field_t,
        loginrsp_field_t,
        order_ex_t,
        EES_CancelOrder,
        EES_OrderMarketRejectField,
        trade_t,
        rsp_info_t> _imp_t;
} // namespace

class td_exchange_t::exchange_imp_t : private _imp_t
{
   public:
      exchange_imp_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password, const std::string& exchange, const std::string& investor, const std::string& appid, const std::string& authcode)
         : _imp_t(ip, broker, user, password, int(0), [exchange, broker, appid, authcode, this]() { auto api = new td_api_t(exchange,broker, appid, authcode); this->api_ = api; return api; }, false), id_(0), account_(investor) {}
      using _imp_t::send;
      using _imp_t::run;

   private:
      virtual void OnQueryAccountPosition(const char* pAccount, EES_AccountPosition* pInv, int nReqId, bool bFinish)
      {
          if(pInv && std::string(pInv->m_Symbol) != "")
          {
              int flag = 1;
              if(pInv->m_PosiDirection == 5)
              {
                  flag = -1;
              }

              auto bid = position_data->add_info();
              bid->set_contract(pInv->m_Symbol);
              bid->set_ydposition(flag * int(pInv->m_OvnQty));
              bid->set_todayposition(flag * int(pInv->m_TodayQty));
              bid->set_positioncost(pInv->m_PositionCost);
              bid->set_opencost(pInv->m_PositionCost);
          } 

          if(bFinish)
          {
              std::shared_ptr<query_result_impt_t> q(new query_result_impt_t);
              q->type = query_result_impt_t::POSITION;
              q->position = position_data;
              q->id = std::to_string(nReqId);
              OnRtnQueryResult(q);
          }
      }  

      virtual void OnQueryAccountTradeFee(const char* pAccount, EES_AccountFee* pInv, bool bFinish) override final
      {
        if(pInv)
        {
            PLOUTUS_LOGD("[REM]<OnQueryAccountTradeFee>m_sectype {} m_symbol {}"
                    "m_exchangeid {} m_prodid {} m_openrationbymoeny {} m_openrationbyvolume {}"
                    "m_closeyesterrationbymoney {} m_closeyesterrationbyvolume {}"
                    "m_closetodayratiobymoney {} m_closetodayratiobyvolume {} m_positiondir {}",
                    pInv->m_SecType, pInv->m_symbol, pInv->m_ExchangeID, pInv->m_ProdID,
                    pInv->m_OpenRatioByMoney, pInv->m_OpenRatioByVolume, pInv->m_CloseYesterdayRatioByMoney,
                    pInv->m_CloseYesterdayRatioByVolume, pInv->m_CloseTodayRatioByMoney,
                    pInv->m_CloseTodayRatioByVolume, pInv->m_PositionDir);
            if (!bFinish && std::string(pInv->m_symbol) == commiss_data.first)
            {
                commiss_data.second->set_contract(pInv->m_symbol);
                commiss_data.second->set_openratiobymoney(pInv->m_OpenRatioByMoney);
                commiss_data.second->set_openratiobyvolume(pInv->m_OpenRatioByVolume);
                commiss_data.second->set_closeratiobymoney(pInv->m_CloseYesterdayRatioByMoney);
                commiss_data.second->set_closeratiobyvolume(pInv->m_CloseYesterdayRatioByVolume);
                commiss_data.second->set_closetodayratiobymoney(pInv->m_CloseTodayRatioByMoney);
                commiss_data.second->set_closetodayratiobyvolume(pInv->m_CloseTodayRatioByVolume);
                commiss_data.second->set_succeed(false);
            }
        }

        if (bFinish)
        {
            std::shared_ptr<query_result_impt_t> q(new query_result_impt_t);
            q->type = query_result_impt_t::COMMISS;
            q->commission = commiss_data.second;
            q->id = "REMPOSITION";
            OnRtnQueryResult(q);
        }
      }

      virtual void OnQueryAccountBP(const char* pAccount, EES_AccountBP* pInv, int nReqId) override final
      {
            if (pInv)
            {
                auto data = customercapital_data->add_info();
                data->set_availablecapital(pInv->m_AvailableBp);
                data->set_frozoncapital(0);
                data->set_marketvalue(0);
            }

            std::shared_ptr<query_result_impt_t> q(new query_result_impt_t);
            q->type = query_result_impt_t::CUSTOMERCAPITAL;
            q->customercapital = customercapital_data;
            q->id = std::to_string(nReqId);
            OnRtnQueryResult(q);
      }

      virtual void OnQuerySymbol(EES_SymbolField* pSymbol, bool bFinish) override final
      {
          if (!instr_data_)
          {
              PLOUTUS_LOGW("[REM] OnQuerySymbol without pending INSTR query");
              return;
          }

          if (pSymbol && std::string(pSymbol->m_symbol) != "")
          {
              auto data = instr_data_->add_data();
              data->set_contract(pSymbol->m_symbol);
              data->set_volumemultiple(pSymbol->m_VolumeMultiple);
              data->set_pricetick(pSymbol->m_PriceTick);
              data->set_opendate(rem_uint_date(pSymbol->m_OpenDate));
              data->set_expiredate(rem_uint_date(pSymbol->m_ExpireDate));
              data->set_startdelivdate(rem_uint_date(pSymbol->m_StartDelivDate));
          }

          if (bFinish)
          {
              std::shared_ptr<query_result_impt_t> q(new query_result_impt_t);
              q->type = query_result_impt_t::INSTRU;
              q->instru = instr_data_;
              q->id = std::to_string(instr_query_id_);
              OnRtnQueryResult(q);
          }
      }

      virtual void OnQueryTradeOrder(const char* pAccount, EES_QueryAccountOrder* pQueryOrder, bool bFinish) override final
      {
          if (!placeorder_data_)
          {
              PLOUTUS_LOGW("[REM] OnQueryTradeOrder without pending PLACEORDER query");
              return;
          }

          if (pQueryOrder && std::string(pQueryOrder->m_symbol) != "" && std::string(pQueryOrder->m_account) == account_)
          {
              const int sign = rem_order_sign(pQueryOrder->m_SideType);
              const unsigned int qty = pQueryOrder->m_Quantity;
              const unsigned int filled = pQueryOrder->m_FilledQty;
              const bool cancelled = (pQueryOrder->m_OrderStatus & EES_OrderStatus_cancelled) != 0;
              const bool closed = rem_order_done(pQueryOrder->m_OrderStatus);
              unsigned int remain = 0;
              unsigned int cancel_vol = 0;
              if (cancelled)
              {
                  cancel_vol = qty > filled ? qty - filled : 0;
              }
              else if (!closed)
              {
                  remain = qty > filled ? qty - filled : 0;
              }

              auto data = placeorder_data_->add_info();
              data->set_contract(pQueryOrder->m_symbol);
              data->set_target_px(pQueryOrder->m_Price);
              data->set_target_vo(sign * static_cast<int64_t>(qty));
              data->set_filled_volume(sign * static_cast<int64_t>(filled));
              data->set_remain_volume(sign * static_cast<int64_t>(remain));
              data->set_cancel_volume(sign * static_cast<int64_t>(cancel_vol));
              data->set_local_id(pQueryOrder->m_ClientOrderToken);
              data->set_exchange_id(pQueryOrder->m_MarketOrderId);
              data->set_done(closed);
          }

          if (bFinish)
          {
              std::shared_ptr<query_result_impt_t> q(new query_result_impt_t);
              q->type = query_result_impt_t::PLACEORDER;
              q->placeorder = placeorder_data_;
              q->id = std::to_string(placeorder_query_id_);
              OnRtnQueryResult(q);
          }
      }

      virtual int do_query_action_with_id(query_order_t & query, td_api_t *api, int id) override final
      {
          if(query.kind() == query_order_t::POSITION)
          {
              position_data.reset(new query_position_t);
              return api->QueryAccountPosition(account_.c_str(), id);
          }

          if (query.kind() == query_order_t::COMMISS)
          {
              commiss_data.first = query.contract();
              commiss_data.second.reset(new query_commission_result);
              return api->QueryAccountTradeFee(account_.c_str());
          }

          if (query.kind() == query_order_t::CUSTOMERCAPITAL)
          {
              customercapital_data.reset(new query_customercapital_t);
              return api->QueryAccountBP(account_.c_str(), id);
          }

          if (query.kind() == query_order_t::INSTR)
          {
              instr_data_.reset(new query_instrument_result);
              instr_query_id_ = id;
              return api->QuerySymbolList();
          }

          if (query.kind() == query_order_t::PLACEORDER)
          {
              placeorder_data_.reset(new query_placeorder_t);
              placeorder_query_id_ = id;
              return api->QueryAccountOrder(account_.c_str());
          }

          if (query.kind() == query_order_t::DEPTH)
          {
              PLOUTUS_LOGW("[REM] DEPTH query is not supported on Td; use Md subscription (mkt.Md.REM for L5 depth, mkt.Md.REMD for L2)");
              return -1;
          }

          PLOUTUS_LOGW("[REM] unsupported query kind {} id {}", static_cast<int>(query.kind()), id);
          return -1;
      }

      virtual void do_proto2td_action(const loginrsp_field_t &, const cancel_order_t & from, EES_CancelOrder &to) override final
      {
          {
              std::ostringstream oss;
              oss << std::hex << from.local_id();
              auto id = std::stoi(oss.str(),nullptr,10);
              std::unique_lock<std::mutex> lock(mutex_);
              to.m_MarketOrderToken = client2market_[id];
          }
          to.m_Quantity = 0;
          strcpy(to.m_Account, account_.c_str());
      }

      virtual std::string do_proto2td_order(const place_order_t & from, order_ex_t & to) override final
      {
          strcpy(to.m_Account, account_.c_str());
          auto side = do_proto2td_direction(from, 1, 2);
          auto direct = do_proto2td_offsetflag(from, 0, 2, 2, 4);
          // BUY 1 SELL 2
          // OPEN 0 CLOSE 2 CLOSE_TODAY 2
          // m_side: BUY_OPEN 1 BUY_CLOSE 3 SELL_OPEN 4 SELL_CLOSE 2
          to.m_Side = side + direct;
          if (to.m_Side==2)
          {
              to.m_Side = 4;
          }
          else if (to.m_Side==4)
          {
              to.m_Side = 2;
          }

          strcpy(to.m_Symbol, from.contract().c_str());
          id_ = (id_ == 0 ? api_->ReqMaxToken() : id_) + 1;
          to.m_ClientOrderToken = id_;
          to.m_SecType = EES_SecType_fut;
          to.m_Price = from.price();
          to.m_Qty = std::abs(from.volume());
          to.m_OptExecFlag = EES_ForceCloseType_not_force_close;
          to.m_Tif = do_proto2td_timecond(from, EES_OrderTif_IOC, EES_OrderTif_Day);
          //to.m_Tif = EES_OrderTif_IOC;
          to.m_MinQty = 0;
          to.m_MarketSessionId = 0;
          to.m_HedgeFlag = EES_HedgeFlag_Speculation;
          return std::to_string(to.m_ClientOrderToken);
      }

      virtual std::string do_get_exch_order_id(const EES_OrderMarketRejectField & order) override final
      {
          return std::to_string(order.m_MarketOrderToken);
      }
    
      virtual std::string do_get_td_place_id(const order_ex_t & order) override final
      {
          {
              std::unique_lock<std::mutex> lock(mutex_);
              client2market_[order.m_ClientOrderToken] = order.m_CustomField;
          }

          return std::to_string(order.m_ClientOrderToken);
      }

      virtual std::string do_get_td_trade_id(const trade_t & trade) override final
      {
          return std::to_string(trade.type == trade_t::EXE ? trade.exe->m_ClientOrderToken : trade.cxl->m_ClientOrderToken);
      }

      virtual std::string do_get_td_order_id(const EES_OrderMarketRejectField & order) override final
      {
          return std::to_string(order.m_MarketOrderToken);
      }

      virtual bool do_td2proto_result(const order_ex_t & order, const rsp_info_t & resp, order_result_t & result) override final
      {
          result.set_exchange_id(order.m_MarketOrderId);
          /*
          if(resp.ErrorID!=0)
          {
              result.set_cancel_volume(result.remain_volume());
              result.set_remain_volume(0);
          }
          */
          return true;
      }

      virtual bool do_td2proto_result(const trade_t & trade, order_result_t & result) override final
      {
          if (result.done())
          {
              return false;
          }

          int64_t current = 0;
          if (trade.type == trade_t::EXE)
          {
              result.set_status(order_result_t::PARTIAL);
              current = result.remain_volume() > 0 ? (int64_t)trade.exe->m_Quantity : -1 * (int64_t)trade.exe->m_Quantity;
              result.set_price(trade.exe->m_Price);
              result.set_filled_volume(current + result.filled_volume());
              result.set_volume(current);
              result.set_cancel(0);
          }
          else
          {
              current = result.remain_volume() > 0 ? (int64_t)trade.cxl->m_Decrement : -1 * (int64_t)trade.cxl->m_Decrement;
              result.set_cancel_volume(current + result.cancel_volume());
              result.set_volume(0);
              result.set_cancel(current);
          }

          result.set_remain_volume(result.remain_volume() - current);
          
          PLOUTUS_LOGD("[REM]: current {} remain {} filled {} cancel {}", current, result.remain_volume(), result.filled_volume(), result.cancel_volume());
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

      virtual bool do_td2proto_result(const EES_OrderMarketRejectField & order, order_result_t & result) override final
      {
          result.set_status(order_result_t::REJECT);
          result.set_done(true);
          return true;
      }

   private:
      EES_ClientToken id_;
      std::string account_;
      td_api_t * api_;
      std::mutex mutex_;
      std::map<EES_ClientToken, EES_MarketToken> client2market_;
      std::shared_ptr<query_position_t> position_data;
      std::pair<std::string, std::shared_ptr<query_commission_result>> commiss_data;
      std::shared_ptr<query_customercapital_t> customercapital_data;
      std::shared_ptr<query_instrument_result> instr_data_;
      std::shared_ptr<query_placeorder_t> placeorder_data_;
      int instr_query_id_ = 0;
      int placeorder_query_id_ = 0;
};

void td_exchange_t::send(msg_t & req, std::shared_ptr<receptor_i> recptor)
{
   return impl_->send(req, recptor);
}

td_exchange_t::td_exchange_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password, const std::string& exchange, const std::string& investor, const std::string& appid, const std::string& authcode)
    : impl_(std::make_unique<exchange_imp_t>(ip, broker, user, password, exchange, investor, appid, authcode))
{
   impl_->run();
}

td_exchange_t::~td_exchange_t()
{
}
