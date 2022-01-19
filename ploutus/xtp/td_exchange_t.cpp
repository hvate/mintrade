/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Zyan Wu
 */

#include "td_exchange_t.h"
#include "xtp_trader_api.h"
#include <ploutus/exchange/ftdc/td_exchange_imp_t.h>
#include <sstream>
#include <string>
#include <cmath>

using namespace ploutus::exchange::ftdc;
using namespace xtp;
using namespace std;
using namespace XTP::API;

namespace ploutus
{
    namespace exchange
    {
        namespace ftdc
        {
            template<>
            struct order_traits<XTPOrderInsertInfo>
            {
                template <typename login_t>
                static void from_login(
                        XTPOrderInsertInfo & order,
                        const login_t &login)
                {
                }
            };
            template<>
            struct order_traits<XTPOrderCancelInfo>
            {
                template <typename login_t>
                static void from_login(
                        XTPOrderCancelInfo & order,
                        const login_t &login)
                {
                }
            };
        }
    }
}
namespace
{
    struct login_field_t
    {
        char BrokerID[64];
        char UserID[64];
        char Password[64];
    };

    class td_api_t
    {
        public:
            td_api_t(const std::string & exchange, uint8_t clientid)
                : market_(exchange == "sh" ? XTP_MKT_SH_A : XTP_MKT_SZ_A),
                phost_(TraderApi::CreateTraderApi(clientid, ".", XTP_LOG_LEVEL_ERROR)),
                session_{0}
            {
            }
            ~td_api_t()
            {
                if (session_)
                {
                    phost_->Logout(session_);
                }
                phost_->Release();
            }
            void SubscribePrivateTopic(XTP_TE_RESUME_TYPE tert)
            {
            }
            void SubscribePublicTopic(XTP_TE_RESUME_TYPE tert)
            {
                phost_->SubscribePublicTopic(tert);
            }
            int ReqOrderInsert(struct XTPOrderInsertInfo * pInsertOrderData, int)
            {
                pInsertOrderData->market = market_;
                return phost_->InsertOrder(pInsertOrderData, session_);
            }
            int ReqOrderAction(struct XTPOrderCancelInfo * pCancelOrderData, int)
            {
                return phost_->CancelOrder(pCancelOrderData->order_xtp_id, session_);
            }
            void Release()
            {
                delete this;
            }
            void Init();
            void RegisterFront(char *pszFrontAddress)
            {
                ip_ = pszFrontAddress;
                if (ip_.substr(0, 6) == "tcp://")
                {
                    ip_ = ip_.substr(6);
                }
                port_ = 6001;
                auto pos = ip_.find(':');
                if (pos != string::npos)
                {
                    port_ = stoi(ip_.substr(pos + 1));
                }
                ip_ = ip_.substr(0, pos);
            }
            void RegisterSpi(TraderSpi *pSpi)
            {
                spi_ = pSpi;
                phost_->RegisterSpi(pSpi);
            }
            int ReqUserLogin(login_field_t *pReqUserLoginField, int);
        private:
            XTP_MARKET_TYPE market_;
            TraderApi * phost_;
            TraderSpi * spi_;
            string ip_;
            int port_;
            uint64_t session_;
    };

    struct loginrsp_field_t
    {
    };

    class td_spi_t: public TraderSpi
    {
        public:
            virtual void OnRspOrderAction(
                    XTPOrderCancelInfo *pInputAction,
                    XTPRI *pRspInfo,
                    int nRequestID,
                    bool bIsLast) = 0;
            virtual void OnRspOrderInsert(
                    XTPOrderInsertInfo *pInputAction,
                    XTPRI *pRspInfo,
                    int nRequestID,
                    bool bIsLast) = 0;
            virtual void OnRtnTrade(XTPTradeReport *pTrade) = 0;
            virtual void OnRtnOrder(XTPOrderInfo *pOrder) = 0;
            virtual void OnFrontConnected() = 0;
            virtual void OnRspUserLogin(
                    loginrsp_field_t *pRspUserLogin,
                    XTPRI *pRspInfo,
                    int nRequestID,
                    bool bIsLast) = 0;
            virtual void OnCancelOrderError(XTPOrderCancelInfo *cancel_info, XTPRI *error_info) final
            {
                static XTPRI noError{};
                if (!error_info)
                {
                    error_info = &noError;
                }
                OnRspOrderAction(cancel_info, error_info, 0, true);
            }
            virtual void OnOrderEvent(XTPOrderInfo *order_info, XTPRI *error_info) final
            {
                if (order_info->order_status != XTP_ORDER_STATUS_INIT
                        && order_info->order_status != XTP_ORDER_STATUS_REJECTED)
                {
                    OnRtnOrder(order_info);
                }
                else
                {
                    XTPRI error;
                    if (!error_info)
                    {
                        error = *error_info;
                    }
                    if (order_info->order_status == XTP_ORDER_STATUS_REJECTED
                            && error.ErrorID != 0)
                    {
                        error.ErrorID = -1;
                    }
                    XTPOrderInsertInfo info{};
                    info.order_xtp_id = order_info->order_xtp_id;
                    info.order_client_id = order_info->order_client_id;
                    OnRspOrderInsert(&info, &error, 0, true);
                }
            }
            virtual void OnTradeEvent(XTPTradeReport *trade_info)
            {
                OnRtnTrade(trade_info);
            }
    };

    void td_api_t::Init()
    {
        static_cast<td_spi_t*>(spi_)->OnFrontConnected();
    }

    int td_api_t::ReqUserLogin(login_field_t *pReqUserLoginField, int nRequestID)
    {
        session_ = phost_->Login(
                ip_.c_str(),
                port_,
                pReqUserLoginField->UserID,
                pReqUserLoginField->Password,
                XTP_PROTOCOL_TCP);
        static loginrsp_field_t rsp{};
        static XTPRI noError{};
        XTPRI * error = session_ != 0 ? &noError : phost_->GetApiLastError();
        static_cast<td_spi_t*>(spi_)->OnRspUserLogin(&rsp, error, 0, true);
        return 0;
    }

    typedef td_exchange_imp_t<
        td_api_t,
        td_spi_t,
        login_field_t,
        loginrsp_field_t,
        XTPOrderInsertInfo,
        XTPOrderCancelInfo,
        XTPOrderInfo,
        XTPTradeReport,
        XTPRI> _imp_t;
}

class td_exchange_t::exchange_imp_t : private _imp_t
{
   public:
      exchange_imp_t(
            const string & ip,
            const string & broker,
            const string & user,
            const string & password,
            const string & exchange)
         : _imp_t(
               ip,
               broker,
               user,
               password,
               XTP_TERT_RESUME,
               [broker, exchange]()
               {
                    return new td_api_t(exchange, stoi(broker));
               },
               false),
          id_(0)
      {
      }
      using _imp_t::send;
      using _imp_t::run;
   private:
      virtual void do_proto2td_action(
              const loginrsp_field_t &,
              const cancel_order_t & from,
              XTPOrderCancelInfo &to) override final
      {
          to.order_xtp_id = stoll(from.exchange_id());
      }
      virtual string do_proto2td_order(
              const place_order_t & from,
              XTPOrderInsertInfo & to) override final
      {
          strcpy(to.ticker, from.contract().c_str());
          to.price_type = XTP_PRICE_LIMIT;
          to.side = do_proto2td_direction(
                  from, XTP_SIDE_BUY, XTP_SIDE_SELL);
          to.price = from.price();
          to.quantity = std::abs(from.volume());
          to.order_client_id = (id_++) % 1000000;
          return to_string(to.order_client_id);
      }
      virtual string do_get_exch_order_id(
          const XTPOrderInfo & order) override final
      {
          return to_string(order.order_xtp_id);
      }
      virtual string do_get_td_place_id(
              const XTPOrderInsertInfo & order) override final
      {
          return to_string(order.order_client_id);
      }
      virtual string do_get_td_trade_id(
              const XTPTradeReport & trade) override final
      {
          return to_string(trade.order_client_id);
      }
      virtual string do_get_td_order_id(
              const XTPOrderInfo & order) override final
      {
          return to_string(order.order_client_id);
      }
      virtual bool do_td2proto_result(
              const XTPOrderInsertInfo & order,
              const XTPRI & resp,
              order_result_t & result) override final
      {
          result.set_exchange_id(to_string(order.order_xtp_id));
          return true;
      }
      virtual bool do_td2proto_result(
              const XTPTradeReport & trade,
              order_result_t & result) override final
      {
          return false;
      }
      virtual bool do_td2proto_result(
              const XTPOrderInfo & order,
              order_result_t & result) override final
      {
          result.set_price(order.price);
          result.set_volume(
                  order.side == XTP_SIDE_BUY
                  ? order.qty_traded
                  : -order.qty_traded);
          result.set_remain_volume(
                  order.side == XTP_SIDE_BUY
                  ? order.qty_left
                  : -order.qty_left);
          switch(order.order_status)
          {
              case XTP_ORDER_STATUS_ALLTRADED:
                  result.set_status(order_result_t::FILLED);
                  result.set_done(true);
                  break;
              case XTP_ORDER_STATUS_PARTTRADEDNOTQUEUEING:
                  result.set_done(true);
                  // no break on purpose
              case XTP_ORDER_STATUS_PARTTRADEDQUEUEING:
                  result.set_status(order_result_t::PARTIAL);
                  break;
              case XTP_ORDER_STATUS_CANCELED:
                  result.set_status(order_result_t::CANCEL);
                  result.set_done(true);
                  break;
              case XTP_ORDER_STATUS_NOTRADEQUEUEING:
                  result.set_status(order_result_t::CANCEL);
                  result.set_done(true);
                  break;
              default:
                  return false;
                  break;
          }
          return true;
      }
   private:
      std::atomic<uint32_t> id_;
};

void td_exchange_t::send(msg_t & req, shared_ptr<receptor_i> recptor)
{
   return impl_->send(req, recptor);
}

td_exchange_t::td_exchange_t(
      const string & ip,
      const string & broker,
      const string & user,
      const string & password,
      const string & exchange):
   impl_(new exchange_imp_t(ip, broker, user, password, exchange))
{
   impl_->run();
}

td_exchange_t::~td_exchange_t()
{
}
