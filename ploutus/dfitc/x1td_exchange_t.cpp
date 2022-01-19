/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Zyan Wu
 */
#include "x1td_exchange_t.h"
#include "X1FtdcTraderApi.h"
#include <ploutus/exchange/ftdc/td_exchange_imp_t.h>
#include <sstream>
#include <string>
#include <cmath>
#include <atomic>
#include <unordered_map>

using namespace ploutus::exchange::ftdc;
using namespace x1ftdcapi;
using namespace dfitc;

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

    struct order_ex_t: public CX1FtdcInsertOrderField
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
}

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
    class td_spi_t: public CX1FtdcTraderSpi
    {
        public:
            virtual void OnRspOrderAction(CX1FtdcCancelOrderField *pInputAction, rsp_info_t *pRspInfo, int nRequestID, bool bIsLast) = 0;
            virtual void OnRspOrderInsert(order_ex_t *pInputOrder, rsp_info_t *pRspInfo, int nRequestID, bool bIsLast) = 0;
            virtual void OnRspUserLogin(CX1FtdcRspUserLoginField *pRspUserLogin, rsp_info_t *pRspInfo, int nRequestID, bool bIsLast) = 0;
            virtual void OnRtnTrade(trade_t *pTrade) = 0;
            virtual void OnRtnOrder(order_reject_t *pTrade) = 0;
            virtual void OnFrontConnected() = 0;

            virtual void OnRspCancelOrder(struct CX1FtdcRspOperOrderField * pRspOrderCancel, struct CX1FtdcRspErrorField * pErrorInfo)
            {
                if(pErrorInfo)
                {
                    logger_t::verbose("<OnRspCancelOrder>Reject. RequestID {} SessionID {} AccountID {} "
                        "ErrorID {} X1OrderID {} LocalOrderID {} ErrorMsg {} InstrumentID {} ",
                        pErrorInfo->RequestID, pErrorInfo->SessionID, pErrorInfo->AccountID, pErrorInfo->ErrorID,
                        pErrorInfo->X1OrderID, pErrorInfo->LocalOrderID, pErrorInfo->ErrorMsg, pErrorInfo->InstrumentID);
                    rsp_info_t rsp{-1, ""};
                    OnRspOrderAction(nullptr, &rsp, 0, true);
                }               
            }

            virtual void OnFrontDisconnected(int nReason) 
            {
                logger_t::verbose("X1 OnFrontDisconnected {}", nReason);
            }

            virtual void OnRspInsertOrder(struct CX1FtdcRspOperOrderField * pRspOrder, struct CX1FtdcRspErrorField * pErrorInfo)
            {
                order_ex_t order = {};
                if(pErrorInfo)
                {
                    logger_t::verbose("<OnRspInsertOrder>Faied. RequestID {} SessionID {} AccountID {} "
                        "ErrorID {} X1OrderID {} LocalOrderID {} ErrorMsg {} InstrumentID {} ",
                        pErrorInfo->RequestID, pErrorInfo->SessionID, pErrorInfo->AccountID, pErrorInfo->ErrorID,
                        pErrorInfo->X1OrderID, pErrorInfo->LocalOrderID, pErrorInfo->ErrorMsg, pErrorInfo->InstrumentID);
                    order.LocalOrderID = pErrorInfo->LocalOrderID;
                    rsp_info_t rsp{-1, ""};
                    OnRspOrderInsert(&order, &rsp, 0, true);
                }
                else
                {
                    logger_t::verbose("<OnRspInsertOrder>Succeed. LocalOrderID {} X1OrderID {} OrderStatus {} "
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
                    logger_t::verbose("<OnRspUserLogin> login failed. nErrorID {} ErrorMsg {} ",pErrorInfo->ErrorID, pErrorInfo->ErrorMsg);
                    rsp_info_t rsp{-1, ""};
                    OnRspUserLogin(pRspUserLogin, &rsp, 0, true);
                }
                else
                {
                    logger_t::verbose("<OnRspUserLogin> login Succeed. ErrorID {} ErrorMsg {} SessionID {} ",pRspUserLogin->ErrorID, 
                        pRspUserLogin->ErrorMsg, pRspUserLogin->SessionID);
                    rsp_info_t rsp{0, ""};
                    OnRspUserLogin(pRspUserLogin,  &rsp, 0, true);
                }
                
            }

            virtual void OnRtnCancelOrder(struct CX1FtdcRspPriCancelOrderField* pCancelOrderData) 
            {
                logger_t::verbose("<OnRtnCancelOrder>LocalOrderID {} OrderSysID {} InstrumentID {} InsertPrice {} "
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
                logger_t::verbose("<OnRtnMatchedInfo>LocalOrderID {} OrderSysID {} MatchID {} InstrumentID {} "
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
                    logger_t::info("[X1]ReqOrderInsert failed {} {} ",ret, pInsertOrderData->LocalOrderID);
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
                logger_t::verbose("ReqUserLogin {} {}",loginField.AccountID, loginField.Password);
                return phost_->ReqUserLogin(&loginField);
                 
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
}

class x1td_exchange_t::exchange_imp_t : private _imp_t
{
   public:
      exchange_imp_t(const std::string & ip, const std::string & broker, const std::string & user, const std::string & password)
          : _imp_t(ip, broker, user, password, X1_PrivateFlow_Req_Resume, new td_api_t, false),
            local_id_(1)
      {
      }
      using _imp_t::send;
      using _imp_t::run;

   private:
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
          logger_t::verbose("[DFITCX1]: current {} remain {} filled {} cancel {}", current, result.remain_volume(), result.filled_volume(), result.cancel_volume());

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
};

void x1td_exchange_t::send(msg_t& req, std::shared_ptr<receptor_i> recptor)
{
    return impl_->send(req, recptor);
}

x1td_exchange_t::x1td_exchange_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password)
    : impl_(new exchange_imp_t(ip, broker, user, password))
{
   impl_->run();
}

x1td_exchange_t::~x1td_exchange_t()
{
}
