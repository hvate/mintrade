/*
 * 2026 Hvate
 * All rights reserved.
 */

#include "x1td_exchange_t.h"
#include "X1FtdcTraderApi.h"
#include "ploutus/exchange/ftdc/td_exchange_imp_t.h"

#include <map>
#include <math.h>
#include <atomic>
#include <sstream>
#include <unordered_map>

using namespace dfitc;
using namespace x1ftdcapi;
using namespace ploutus::exchange::ftdc;

namespace
{
    struct login_field_t
    {
        TX1FtdcAccountIDType    BrokerID;
        TX1FtdcAccountIDType    UserID;
        TX1FtdcPasswdType       Password;
    };

    struct rsp_info_t
    {
        int ErrorID;
        char ErrorMsg[128];
    };

    struct order_ex_t : public CX1FtdcInsertOrderField
    {
        long X1OrderID;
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
            CX1FtdcRspPriMatchInfoField *exe;
            CX1FtdcRspPriCancelOrderField *cxl;
        };
    };

    struct order_reject_t
    {
        long LocalOrderID;
    };
} // namespace

namespace ploutus
{
    namespace exchange
    {
        namespace ftdc
        {
            template <>
            struct order_traits<CX1FtdcCancelOrderField>
            {
                static void from_login(CX1FtdcCancelOrderField & order, const login_field_t &login)
                {
                    strcpy(order.AccountID, login.UserID);
                }
            };

            template <>
            struct order_traits<order_ex_t>
            {
                static void from_login(order_ex_t & order, const login_field_t &login)
                {
                    strcpy(order.AccountID, login.UserID);
                }
            };
        }
    }
   
}

namespace
{
    class td_spi_t : public CX1FtdcTraderSpi
    {
        public:
            virtual void OnFrontConnected() = 0;
            virtual void OnRtnTrade(trade_t *pTrade) = 0;
            virtual void OnRtnOrder(order_reject_t *pTrade) = 0;
            virtual void OnRspOrderInsert(order_ex_t *pInputOrder, rsp_info_t *pRspInfo, int nRequestID, bool bIsLast) = 0;
            virtual void OnRspOrderAction(CX1FtdcCancelOrderField *pInputAction, rsp_info_t *pRspInfo, int nRequestID, bool bIsLast) = 0;
            virtual void OnRspUserLogin(CX1FtdcRspUserLoginField *pRspUserLogin, rsp_info_t *pRspInfo, int nRequestID, bool bIsLast) = 0;

            virtual void OnRspCancelOrder(struct CX1FtdcRspOperOrderField * pRspOrderCancel, struct CX1FtdcRspErrorField * pErrorInfo)
            {
                if(pErrorInfo)
                {
                    PLOUTUS_LOGD("<OnRspCancelOrder>Reject. RequestID {} SessionID {} AccountID {} "
                        "ErrorID {} X1OrderID {} LocalOrderID {} ErrorMsg {} InstrumentID {} ",
                        pErrorInfo->RequestID, pErrorInfo->SessionID, pErrorInfo->AccountID, pErrorInfo->ErrorID,
                        pErrorInfo->X1OrderID, pErrorInfo->LocalOrderID, pErrorInfo->ErrorMsg, pErrorInfo->InstrumentID);

                    rsp_info_t rsp {-1, ""};
                    CX1FtdcCancelOrderField stub{};
                    stub.LocalOrderID = pErrorInfo->LocalOrderID;
                    stub.X1OrderID = pErrorInfo->X1OrderID;
                    OnRspOrderAction(&stub, &rsp, 0, true);
                }               
            }

            virtual void OnFrontDisconnected(int nReason) 
            {
                PLOUTUS_LOGD("X1 OnFrontDisconnected {}", nReason);
            }

            virtual void OnRspInsertOrder(struct CX1FtdcRspOperOrderField * pRspOrder, struct CX1FtdcRspErrorField * pErrorInfo)
            {
                order_ex_t order = {};
                if(pErrorInfo)
                {
                    PLOUTUS_LOGD("<OnRspInsertOrder>Faied. RequestID {} SessionID {} AccountID {} "
                        "ErrorID {} X1OrderID {} LocalOrderID {} ErrorMsg {} InstrumentID {} ",
                        pErrorInfo->RequestID, pErrorInfo->SessionID, pErrorInfo->AccountID, pErrorInfo->ErrorID,
                        pErrorInfo->X1OrderID, pErrorInfo->LocalOrderID, pErrorInfo->ErrorMsg, pErrorInfo->InstrumentID);
                    order.LocalOrderID = pErrorInfo->LocalOrderID;
                    rsp_info_t rsp{-1, ""};
                    OnRspOrderInsert(&order, &rsp, 0, true);
                }
                else
                {
                    PLOUTUS_LOGD("<OnRspInsertOrder>Succeed. LocalOrderID {} X1OrderID {} OrderStatus {} "
                        "RequestID {} Fee {} Margin {} SessionID {} BuySellType {} OpenCloseType {} InsertPrice {} "
                        "OrderAmount {} ", pRspOrder->LocalOrderID, pRspOrder->X1OrderID, pRspOrder->OrderStatus,
                        pRspOrder->RequestID, pRspOrder->Fee, pRspOrder->Margin, pRspOrder->SessionID, pRspOrder->BuySellType,
                        pRspOrder->OpenCloseType, pRspOrder->InsertPrice, pRspOrder->OrderAmount);
                    order.LocalOrderID = pRspOrder->LocalOrderID;
                    order.X1OrderID = pRspOrder->X1OrderID;
                    rsp_info_t rsp{0, ""};
                    OnRspOrderInsert(&order, &rsp, 0, true);
                }
            }

            virtual void OnRspUserLogin(struct CX1FtdcRspUserLoginField * pRspUserLogin, struct CX1FtdcRspErrorField * pErrorInfo) 
            {
                if (pErrorInfo)
                {
                    PLOUTUS_LOGD("<OnRspUserLogin> login failed. nErrorID {} ErrorMsg {} ",pErrorInfo->ErrorID, pErrorInfo->ErrorMsg);
                    rsp_info_t rsp{-1, ""};
                    OnRspUserLogin(pRspUserLogin, &rsp, 0, true);
                }
                else
                {
                    PLOUTUS_LOGD("<OnRspUserLogin> login Succeed. ErrorID {} ErrorMsg {} SessionID {} ",pRspUserLogin->ErrorID, 
                        pRspUserLogin->ErrorMsg, pRspUserLogin->SessionID);
                    rsp_info_t rsp{0, ""};
                    OnRspUserLogin(pRspUserLogin,  &rsp, 0, true);
                }
                
            }

            virtual void OnRtnCancelOrder(struct CX1FtdcRspPriCancelOrderField* pCancelOrderData) 
            {
                PLOUTUS_LOGD("<OnRtnCancelOrder>LocalOrderID {} OrderSysID {} InstrumentID {} InsertPrice {} "
                      "BuySellType {} OpenCloseType {} CancelAmount {} X1OrderID {} Speculator {} ExchangeID {} "
                      "CanceledTime {} SessionID {} OrderStatus {} InstrumentType {} AccountID {} OrderAmount {}  "
                      "Margin {} Fee {} CustomCategory {} ProfitLossPrice {} MinMatchAmount {} InsertType {} "
                      "ClientID {} ErrorID {} StatusMsg {} OrderProperty {} PriFlowNo {}", pCancelOrderData->LocalOrderID, 
                      pCancelOrderData->OrderSysID, pCancelOrderData->InstrumentID, pCancelOrderData->InsertPrice, 
                      pCancelOrderData->BuySellType, pCancelOrderData->OpenCloseType, pCancelOrderData->CancelAmount, 
                      pCancelOrderData->X1OrderID, pCancelOrderData->Speculator, pCancelOrderData->ExchangeID, 
                      pCancelOrderData->CanceledTime, pCancelOrderData->SessionID, pCancelOrderData->OrderStatus, 
                      pCancelOrderData->InstrumentType, pCancelOrderData->AccountID, pCancelOrderData->OrderAmount, 
                      pCancelOrderData->Margin, pCancelOrderData->Fee, pCancelOrderData->CustomCategory, 
                      pCancelOrderData->ProfitLossPrice, pCancelOrderData->MinMatchAmount, pCancelOrderData->InsertType,
                      pCancelOrderData->ClientID, pCancelOrderData->ErrorID, pCancelOrderData->StatusMsg, 
                      pCancelOrderData->OrderProperty, pCancelOrderData->PriFlowNo);
                trade_t trade;
                trade.type = trade_t::CXL;
                trade.cxl = pCancelOrderData;
                OnRtnTrade(&trade);
            }

            virtual void OnRtnMatchedInfo(struct CX1FtdcRspPriMatchInfoField * pRtnMatchData)
            {
                PLOUTUS_LOGD("<OnRtnMatchedInfo>LocalOrderID {} OrderSysID {} MatchID {} InstrumentID {} "
                      "BuySellType {} OpenCloseType {} MatchedPrice {} OrderAmount {} MatchedAmount {} "
                      "MatchedTime {} InsertPrice {} X1OrderID {} MatchType {} Speculator {} ExchangeID {} "
                      "Fee {} SessionID {} InstrumentType {} AccountID {} OrderStatus {} Margin {} "
                      "FrozenCapita {} AdjustmentInfo {} CustomCategory {} Turnover {} OrderType {} "
                      "InsertType {} ClientID {} PriFlowNo {}", pRtnMatchData->LocalOrderID, pRtnMatchData->OrderSysID,
                      pRtnMatchData->MatchID, pRtnMatchData->InstrumentID, pRtnMatchData->BuySellType, 
                      pRtnMatchData->OpenCloseType, pRtnMatchData->MatchedPrice, pRtnMatchData->OrderAmount, 
                      pRtnMatchData->MatchedAmount, pRtnMatchData->MatchedTime, pRtnMatchData->InsertPrice, 
                      pRtnMatchData->X1OrderID, pRtnMatchData->MatchType, pRtnMatchData->Speculator, 
                      pRtnMatchData->ExchangeID, pRtnMatchData->Fee, pRtnMatchData->SessionID,
                      pRtnMatchData->InstrumentType, pRtnMatchData->AccountID, pRtnMatchData->OrderStatus,
                      pRtnMatchData->Margin, pRtnMatchData->FrozenCapita, pRtnMatchData->AdjustmentInfo, 
                      pRtnMatchData->CustomCategory, pRtnMatchData->Turnover, pRtnMatchData->OrderType,
                      pRtnMatchData->InsertType, pRtnMatchData->ClientID, pRtnMatchData->PriFlowNo);
                trade_t trade;
                trade.type = trade_t::EXE;
                trade.exe = pRtnMatchData;
                OnRtnTrade(&trade);
            }

    };

    class td_api_t
    {
        public:
            td_api_t()
              : phost_(CX1FtdcTraderApi::CreateCX1FtdcTraderApi()),
                req_id_(0)
            {
            }

            ~td_api_t()
            {
                phost_->Release();
            }

            void SubscribePrivateTopic(int tert)
            {
            }

            void SubscribePublicTopic(int)
            {
            }

            int ReqOrderInsert(struct order_ex_t * pInsertOrderData, int)
            {
                pInsertOrderData->RequestID = req_id_++;
                int ret = phost_->ReqInsertOrder(pInsertOrderData);
                if(ret != 0)
                {
                    PLOUTUS_LOGI("[X1]ReqOrderInsert failed {} {} ",ret, pInsertOrderData->LocalOrderID);
                    rsp_info_t rsp{-1, ""};
                    static_cast<td_spi_t *>(spi_)->OnRspOrderInsert(pInsertOrderData, &rsp, 0, true);
                }
                return ret;
            }

            int ReqOrderAction(struct CX1FtdcCancelOrderField * pCancelOrderData, int)
            {
                pCancelOrderData->RequestID = req_id_++;
                return phost_->ReqCancelOrder(pCancelOrderData);
            }

            void Release()
            {
                delete this;
            }

            void Init()
            {
                phost_->Init(front_addr_, spi_);
                phost_->SubscribePrivateTopic(X1_PrivateFlow_Req_Quick, 0);
            }

            void RegisterFront(char *pszFrontAddress)
            {
                front_addr_ = pszFrontAddress;
            }

            void RegisterSpi(CX1FtdcTraderSpi *pSpi)
            {
                spi_ = pSpi;
            }

            int ReqUserLogin(login_field_t *pReqUserLoginField, int)
            {
                CX1FtdcReqUserLoginField loginField = {};
                strcpy_s(loginField.AccountID, pReqUserLoginField->UserID);
                strcpy_s(loginField.Password, pReqUserLoginField->Password);
                PLOUTUS_LOGD("ReqUserLogin {} {}",loginField.AccountID, loginField.Password);
                return phost_->ReqUserLogin(&loginField);
                 
            }

            int ReqQryPosition(CX1FtdcQryPositionField *field)
            {
                return phost_->ReqQryPosition(field);
            }

            int ReqQryCustomerCapital(CX1FtdcQryCapitalField *field)
            {
                return phost_->ReqQryCustomerCapital(field);
            }

            int ReqQryExchangeInstrument(CX1FtdcQryExchangeInstrumentField *field)
            {
                return phost_->ReqQryExchangeInstrument(field);
            }

            int ReqQryOrderInfo(CX1FtdcQryOrderField *field)
            {
                return phost_->ReqQryOrderInfo(field);
            }

        private:
            CX1FtdcTraderApi * phost_;
            CX1FtdcTraderSpi * spi_;
            char * front_addr_;
            std::atomic<long> req_id_;
            bool login;
    };

    

    typedef td_exchange_imp_t<
        td_api_t,
        td_spi_t,
        login_field_t,
        CX1FtdcRspUserLoginField,
        order_ex_t,
        CX1FtdcCancelOrderField,
        order_reject_t,
        trade_t,
        rsp_info_t> _imp_t;
} // namespace

class x1td_exchange_t::exchange_imp_t : private _imp_t
{
   public:
      exchange_imp_t(const std::string & ip, const std::string & broker, const std::string & user, const std::string & password)
        : _imp_t(ip, broker, user, password, X1_PrivateFlow_Req_Resume, new td_api_t, false),
          local_id_(1),
          account_(user)
      {
      }
      using _imp_t::send;
      using _imp_t::run;

   private:
      static int x1_query_request_id(int fallback, CX1FtdcRspErrorField *error_info)
      {
          if (error_info && error_info->RequestID != 0)
          {
              return error_info->RequestID;
          }
          return fallback;
      }

      static int x1_position_sign(TX1FtdcBuySellTypeType buy_sell)
      {
          return buy_sell == X1_FTDC_SPD_SELL ? -1 : 1;
      }

      static bool x1_order_done(TX1FtdcOrderAnswerStatusType status)
      {
          switch (status)
          {
              case X1_FTDC_SPD_IN_QUEUE:
              case X1_FTDC_SPD_PARTIAL:
              case X1_FTDC_SPD_IN_CANCELING:
              case X1_FTDC_SPD_TRIGGERED:
                  return false;
              default:
                  return true;
          }
      }

      virtual void OnRspQryPosition(CX1FtdcRspPositionField *pPositionInfoRtn, CX1FtdcRspErrorField *pErrorInfo, bool bIsLast) override final
      {
          const int request_id = pPositionInfoRtn ? pPositionInfoRtn->RequestID : x1_query_request_id(-1, pErrorInfo);
          auto position_data = find_pending_position(request_id);
          if (!position_data)
          {
              PLOUTUS_LOGW("[X1TD] QryPosition unknown request_id={}", request_id);
              if (bIsLast && pErrorInfo && pErrorInfo->ErrorID != 0)
              {
                  fail_query_rsp(request_id, pErrorInfo->ErrorID);
              }
              return;
          }

          if (pPositionInfoRtn && pPositionInfoRtn->PositionAmount != 0)
          {
              const int flag = x1_position_sign(pPositionInfoRtn->BuySellType);
              auto p = position_data->add_info();
              p->set_contract(pPositionInfoRtn->InstrumentID);
              p->set_position(flag * pPositionInfoRtn->PositionAmount);
              p->set_todayposition(flag * pPositionInfoRtn->TodayAmount);
              p->set_ydposition(flag * pPositionInfoRtn->LastAmount);
              p->set_positioncost(pPositionInfoRtn->PositionAvgPrice * pPositionInfoRtn->PositionAmount);
              p->set_opencost(pPositionInfoRtn->OpenAvgPrice);
              p->set_positionprofit(pPositionInfoRtn->ProfitLoss);
              p->set_usemargin(pPositionInfoRtn->Margin);
          }

          if (!bIsLast)
          {
              return;
          }

          position_data = take_pending_position(request_id);
          if (pErrorInfo && pErrorInfo->ErrorID != 0)
          {
              PLOUTUS_LOGW("[X1TD] QryPosition ErrorID={} {}", pErrorInfo->ErrorID, pErrorInfo->ErrorMsg);
              fail_query_rsp(request_id, pErrorInfo->ErrorID);
              return;
          }

          position_data->set_succeed(true);
          std::shared_ptr<query_result_impt_t> q(new query_result_impt_t);
          q->type = query_result_impt_t::POSITION;
          q->position = position_data;
          q->id = std::to_string(request_id);
          OnRtnQueryResult(q);
      }

      virtual void OnRspCustomerCapital(CX1FtdcRspCapitalField *pCapitalInfoRtn, CX1FtdcRspErrorField *pErrorInfo, bool bIsLast) override final
      {
          const int request_id = pCapitalInfoRtn ? pCapitalInfoRtn->RequestID : x1_query_request_id(-1, pErrorInfo);
          auto customercapital_data = find_pending_customercapital(request_id);
          if (!customercapital_data)
          {
              PLOUTUS_LOGW("[X1TD] QryCustomerCapital unknown request_id={}", request_id);
              if (bIsLast && pErrorInfo && pErrorInfo->ErrorID != 0)
              {
                  fail_query_rsp(request_id, pErrorInfo->ErrorID);
              }
              return;
          }

          if (pCapitalInfoRtn)
          {
              auto data = customercapital_data->add_info();
              data->set_availablecapital(pCapitalInfoRtn->Available);
              data->set_frozoncapital(pCapitalInfoRtn->FrozenMargin);
              data->set_frozonmargin(pCapitalInfoRtn->FrozenMargin);
              data->set_marketvalue(pCapitalInfoRtn->Margin);
          }

          if (!bIsLast)
          {
              return;
          }

          customercapital_data = take_pending_customercapital(request_id);
          if (pErrorInfo && pErrorInfo->ErrorID != 0)
          {
              PLOUTUS_LOGW("[X1TD] QryCustomerCapital ErrorID={} {}", pErrorInfo->ErrorID, pErrorInfo->ErrorMsg);
              fail_query_rsp(request_id, pErrorInfo->ErrorID);
              return;
          }

          customercapital_data->set_succeed(true);
          std::shared_ptr<query_result_impt_t> q(new query_result_impt_t);
          q->type = query_result_impt_t::CUSTOMERCAPITAL;
          q->customercapital = customercapital_data;
          q->id = std::to_string(request_id);
          OnRtnQueryResult(q);
      }

      virtual void OnRspQryExchangeInstrument(CX1FtdcRspExchangeInstrumentField *pInstrumentData, CX1FtdcRspErrorField *pErrorInfo, bool bIsLast) override final
      {
          const int request_id = pInstrumentData ? pInstrumentData->RequestID : x1_query_request_id(-1, pErrorInfo);
          auto instr_data = find_pending_instr(request_id);
          if (!instr_data)
          {
              PLOUTUS_LOGW("[X1TD] QryExchangeInstrument unknown request_id={}", request_id);
              if (bIsLast && pErrorInfo && pErrorInfo->ErrorID != 0)
              {
                  fail_query_rsp(request_id, pErrorInfo->ErrorID);
              }
              return;
          }

          if (pInstrumentData && pInstrumentData->InstrumentID[0] != '\0')
          {
              auto data = instr_data->add_data();
              data->set_contract(pInstrumentData->InstrumentID);
              data->set_volumemultiple(pInstrumentData->ContractMultiplier);
              data->set_pricetick(pInstrumentData->MinPriceFluctuation);
          }

          if (!bIsLast)
          {
              return;
          }

          instr_data = take_pending_instr(request_id);
          if (pErrorInfo && pErrorInfo->ErrorID != 0)
          {
              PLOUTUS_LOGW("[X1TD] QryExchangeInstrument ErrorID={} {}", pErrorInfo->ErrorID, pErrorInfo->ErrorMsg);
              fail_query_rsp(request_id, pErrorInfo->ErrorID);
              return;
          }

          std::shared_ptr<query_result_impt_t> q(new query_result_impt_t);
          q->type = query_result_impt_t::INSTRU;
          q->instru = instr_data;
          q->id = std::to_string(request_id);
          OnRtnQueryResult(q);
      }

      virtual void OnRspQryOrderInfo(CX1FtdcRspOrderField *pRtnOrderData, CX1FtdcRspErrorField *pErrorInfo, bool bIsLast) override final
      {
          const int request_id = pRtnOrderData ? pRtnOrderData->RequestID : x1_query_request_id(-1, pErrorInfo);
          auto placeorder_data = find_pending_placeorder(request_id);
          if (!placeorder_data)
          {
              PLOUTUS_LOGW("[X1TD] QryOrderInfo unknown request_id={}", request_id);
              if (bIsLast && pErrorInfo && pErrorInfo->ErrorID != 0)
              {
                  fail_query_rsp(request_id, pErrorInfo->ErrorID);
              }
              return;
          }

          if (pRtnOrderData)
          {
              const int sign = x1_position_sign(pRtnOrderData->BuySellType);
              auto data = placeorder_data->add_info();
              data->set_contract(pRtnOrderData->InstrumentID);
              data->set_target_px(pRtnOrderData->InsertPrice);
              data->set_target_vo(sign * static_cast<int64_t>(pRtnOrderData->OrderAmount));
              data->set_filled_volume(sign * static_cast<int64_t>(pRtnOrderData->MatchedAmount));
              const int64_t remain = static_cast<int64_t>(pRtnOrderData->OrderAmount)
                  - static_cast<int64_t>(pRtnOrderData->MatchedAmount)
                  - static_cast<int64_t>(pRtnOrderData->CancelAmount);
              data->set_remain_volume(sign * remain);
              data->set_cancel_volume(sign * static_cast<int64_t>(pRtnOrderData->CancelAmount));
              data->set_local_id(pRtnOrderData->LocalOrderID);
              data->set_exchange_id(std::to_string(pRtnOrderData->X1OrderID));
              data->set_done(x1_order_done(pRtnOrderData->OrderStatus));
          }

          if (!bIsLast)
          {
              return;
          }

          placeorder_data = take_pending_placeorder(request_id);
          if (pErrorInfo && pErrorInfo->ErrorID != 0)
          {
              PLOUTUS_LOGW("[X1TD] QryOrderInfo ErrorID={} {}", pErrorInfo->ErrorID, pErrorInfo->ErrorMsg);
              fail_query_rsp(request_id, pErrorInfo->ErrorID);
              return;
          }

          std::shared_ptr<query_result_impt_t> q(new query_result_impt_t);
          q->type = query_result_impt_t::PLACEORDER;
          q->placeorder = placeorder_data;
          q->id = std::to_string(request_id);
          OnRtnQueryResult(q);
      }

      virtual int do_query_action_with_id(query_order_t & query, td_api_t *api, int id) override final
      {
          if (query.kind() == query_order_t::POSITION)
          {
              put_pending_position(id, std::make_shared<query_position_t>());
              CX1FtdcQryPositionField req{};
              req.RequestID = id;
              strcpy_s(req.AccountID, account_.c_str());
              if (!query.contract().empty())
              {
                  strcpy_s(req.InstrumentID, query.contract().c_str());
              }
              req.InstrumentType = X1FTDC_INSTRUMENT_TYPE_COMM;
              return api->ReqQryPosition(&req);
          }

          if (query.kind() == query_order_t::CUSTOMERCAPITAL)
          {
              put_pending_customercapital(id, std::make_shared<query_customercapital_t>());
              CX1FtdcQryCapitalField req{};
              req.RequestID = id;
              strcpy_s(req.AccountID, account_.c_str());
              return api->ReqQryCustomerCapital(&req);
          }

          if (query.kind() == query_order_t::INSTR)
          {
              put_pending_instr(id, std::make_shared<query_instrument_result>());
              CX1FtdcQryExchangeInstrumentField req{};
              req.RequestID = id;
              strcpy_s(req.AccountID, account_.c_str());
              req.InstrumentType = X1FTDC_INSTRUMENT_TYPE_COMM;
              return api->ReqQryExchangeInstrument(&req);
          }

          if (query.kind() == query_order_t::PLACEORDER)
          {
              put_pending_placeorder(id, std::make_shared<query_placeorder_t>());
              CX1FtdcQryOrderField req{};
              req.RequestID = id;
              strcpy_s(req.AccountID, account_.c_str());
              req.InstrumentType = X1FTDC_INSTRUMENT_TYPE_COMM;
              if (!query.contract().empty())
              {
                  strcpy_s(req.InstrumentID, query.contract().c_str());
              }

              return api->ReqQryOrderInfo(&req);
          }

          if (query.kind() == query_order_t::COMMISS)
          {
              PLOUTUS_LOGW("[X1TD] COMMISS query is not supported (X1 TraderApi has no commission-rate query)");
              return -1;
          }

          if (query.kind() == query_order_t::DEPTH)
          {
              PLOUTUS_LOGW("[X1TD] DEPTH query is not supported on Td; use mkt.Md.XSPEED / XSPEED_L2");
              return -1;
          }

          PLOUTUS_LOGW("[X1TD] unsupported query kind {} id {}", static_cast<int>(query.kind()), id);
          return -1;
      }

      virtual void clear_pending_query_context(int request_id) override
      {
          erase_pending_query(request_id);
      }

      static std::string _to_hexstr(uint64_t num)
      {
          std::stringstream stream;
          stream << std::hex << num;
          return stream.str();
      }

      virtual void do_proto2td_action(const CX1FtdcRspUserLoginField & login, const cancel_order_t & from, CX1FtdcCancelOrderField &to) override final
      {
          to.LocalOrderID = from.local_id();
          to.X1OrderID = std::stol(from.exchange_id());
          {
              std::unique_lock<std::mutex> lock(mutex_);
              strcpy(to.InstrumentID, id_contract[from.local_id()].c_str());
          }   
      }
      
      virtual std::string do_proto2td_order(const place_order_t & from, order_ex_t & to) override final
      {
          strcpy_s(to.InstrumentID, from.contract().c_str());
          to.BuySellType = do_proto2td_direction(from, X1_FTDC_SPD_BUY, X1_FTDC_SPD_SELL);
          to.OpenCloseType = do_proto2td_offsetflag(from, X1_FTDC_SPD_OPEN, X1_FTDC_SPD_CLOSE, X1_FTDC_SPD_CLOSETODAY, X1_FTDC_SPD_CLOSETODAY);
          to.LocalOrderID = local_id_++;
          to.InsertPrice = from.price();
          to.OrderAmount = std::abs(from.volume());
          to.Speculator = X1_FTDC_SPD_SPECULATOR;
          to.OrderProperty = do_proto2td_timecond(from, X1_FTDC_SP_FAK, X1_FTDC_SP_NON);
          to.OrderType = X1_FTDC_LIMITORDER;
          to.InstrumentType = X1FTDC_INSTRUMENT_TYPE_COMM;
          to.InsertType = X1_FTDC_BASIC_ORDER;
          {
              std::unique_lock<std::mutex> lock(mutex_);
              id_contract[to.LocalOrderID] = from.contract();
          }

          return _to_hexstr(to.LocalOrderID);
      }

      virtual std::string do_get_exch_order_id(const order_reject_t & order) override final
      {
          return "";
      }

      virtual std::string do_get_td_place_id(const order_ex_t & order) override final
      {
          return _to_hexstr(order.LocalOrderID);
      }

      virtual std::string do_get_td_trade_id(const trade_t & trade) override final
      {
          return trade.type == trade_t::EXE ? _to_hexstr(trade.exe->LocalOrderID) : _to_hexstr(trade.cxl->LocalOrderID);
      }

      virtual std::string do_get_td_order_id(const order_reject_t & order) override final
      {
          return _to_hexstr(order.LocalOrderID);
      }

      virtual bool do_td2proto_result(const order_ex_t & order, const rsp_info_t & resp, order_result_t & result) override final
      {
          if(resp.ErrorID!=0)
          {
              result.set_cancel_volume(result.remain_volume());
              result.set_remain_volume(0);
              return true;
          }

          result.set_exchange_id(std::to_string(order.X1OrderID));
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
              current = result.remain_volume() > 0 ? (int64_t)trade.exe->MatchedAmount : -1 * (int64_t)trade.exe->MatchedAmount;
              result.set_price(trade.exe->MatchedPrice);
              result.set_filled_volume(current + result.filled_volume());
              result.set_volume(current);
              result.set_cancel(0);
          }
          else
          {
              current = result.remain_volume() > 0 ? (int64_t)trade.cxl->CancelAmount : -1 * (int64_t)trade.cxl->CancelAmount;
              result.set_cancel_volume(current + result.cancel_volume());
              result.set_volume(0);
              result.set_cancel(current);
          }

          result.set_remain_volume(result.remain_volume() - current);
          PLOUTUS_LOGD("[DFITCX1]: current {} remain {} filled {} cancel {}", current, result.remain_volume(), result.filled_volume(), result.cancel_volume());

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

      virtual bool do_td2proto_result(const order_reject_t & order, order_result_t & result) override final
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
      std::atomic<long> local_id_;
      std::string account_;

      std::map<int, std::shared_ptr<query_position_t>> pending_position_;
      std::map<int, std::shared_ptr<query_placeorder_t>> pending_placeorder_;
      std::map<int, std::shared_ptr<query_instrument_result>> pending_instr_;
      std::map<int, std::shared_ptr<query_customercapital_t>> pending_customercapital_;

      void erase_pending_query(int id)
      {
          std::unique_lock<std::mutex> lock(query_mutex_);
          pending_position_.erase(id);
          pending_placeorder_.erase(id);
          pending_instr_.erase(id);
          pending_customercapital_.erase(id);
      }

      void put_pending_position(int id, std::shared_ptr<query_position_t> buf)
      {
          std::unique_lock<std::mutex> lock(query_mutex_);
          pending_position_[id] = std::move(buf);
      }

      void put_pending_placeorder(int id, std::shared_ptr<query_placeorder_t> buf)
      {
          std::unique_lock<std::mutex> lock(query_mutex_);
          pending_placeorder_[id] = std::move(buf);
      }

      void put_pending_instr(int id, std::shared_ptr<query_instrument_result> buf)
      {
          std::unique_lock<std::mutex> lock(query_mutex_);
          pending_instr_[id] = std::move(buf);
      }

      void put_pending_customercapital(int id, std::shared_ptr<query_customercapital_t> buf)
      {
          std::unique_lock<std::mutex> lock(query_mutex_);
          pending_customercapital_[id] = std::move(buf);
      }

      std::shared_ptr<query_position_t> find_pending_position(int id)
      {
          std::unique_lock<std::mutex> lock(query_mutex_);
          auto it = pending_position_.find(id);
          return it == pending_position_.end() ? nullptr : it->second;
      }

      std::shared_ptr<query_placeorder_t> find_pending_placeorder(int id)
      {
          std::unique_lock<std::mutex> lock(query_mutex_);
          auto it = pending_placeorder_.find(id);
          return it == pending_placeorder_.end() ? nullptr : it->second;
      }

      std::shared_ptr<query_instrument_result> find_pending_instr(int id)
      {
          std::unique_lock<std::mutex> lock(query_mutex_);
          auto it = pending_instr_.find(id);
          return it == pending_instr_.end() ? nullptr : it->second;
      }

      std::shared_ptr<query_customercapital_t> find_pending_customercapital(int id)
      {
          std::unique_lock<std::mutex> lock(query_mutex_);
          auto it = pending_customercapital_.find(id);
          return it == pending_customercapital_.end() ? nullptr : it->second;
      }

      std::shared_ptr<query_position_t> take_pending_position(int id)
      {
          std::unique_lock<std::mutex> lock(query_mutex_);
          auto it = pending_position_.find(id);
          if (it == pending_position_.end())
          {
              return nullptr;
          }
          auto buf = it->second;
          pending_position_.erase(it);
          return buf;
      }

      std::shared_ptr<query_placeorder_t> take_pending_placeorder(int id)
      {
          std::unique_lock<std::mutex> lock(query_mutex_);
          auto it = pending_placeorder_.find(id);
          if (it == pending_placeorder_.end())
          {
              return nullptr;
          }
          auto buf = it->second;
          pending_placeorder_.erase(it);
          return buf;
      }

      std::shared_ptr<query_instrument_result> take_pending_instr(int id)
      {
          std::unique_lock<std::mutex> lock(query_mutex_);
          auto it = pending_instr_.find(id);
          if (it == pending_instr_.end())
          {
              return nullptr;
          }
          auto buf = it->second;
          pending_instr_.erase(it);
          return buf;
      }

      std::shared_ptr<query_customercapital_t> take_pending_customercapital(int id)
      {
          std::unique_lock<std::mutex> lock(query_mutex_);
          auto it = pending_customercapital_.find(id);
          if (it == pending_customercapital_.end())
          {
              return nullptr;
          }
          auto buf = it->second;
          pending_customercapital_.erase(it);
          return buf;
      }

      std::mutex query_mutex_;
};

void x1td_exchange_t::send(msg_t& req, std::shared_ptr<receptor_i> recptor)
{
    return impl_->send(req, recptor);
}

x1td_exchange_t::x1td_exchange_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password)
  : impl_(std::make_unique<exchange_imp_t>(ip, broker, user, password))
{
   impl_->run();
}

x1td_exchange_t::~x1td_exchange_t()
{
}
