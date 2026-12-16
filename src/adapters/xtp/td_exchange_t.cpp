/*
 * 2026 Hvate
 * All rights reserved.
 *
 * td_exchange_t — 把 XTP 的 TraderApi 包成 FTDC 交易模板要的 API / SPI，再实例化模板；断线后由模板的重连线程重新 Login。
 */

#include "td_exchange_t.h"
#include "xtp_trader_api.h"
#include <ploutus/utils/cstr_copy.h>
#include <ploutus/exchange/ftdc/td_exchange_imp_t.h>

#include <atomic>
#include <math.h>
#include <sstream>

using namespace xtp;
using namespace XTP::API;
using namespace ploutus::exchange::ftdc;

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
                static void from_login(XTPOrderInsertInfo& order, const login_t& login)
                {
                }
            };

            template<>
            struct order_traits<XTPOrderCancelInfo>
            {
                template <typename login_t>
                static void from_login(XTPOrderCancelInfo& order, const login_t& login)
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
            td_api_t(const std::string& exchange, uint8_t clientid)
              : td_api_t(exchange, TraderApi::CreateTraderApi(clientid, ".", XTP_LOG_LEVEL_ERROR))
            {
            }

            // 用给定的柜台 API 实例（单测里的假实现）；析构时照样 Release
            td_api_t(const std::string& exchange, TraderApi* api)
              : market_(exchange == "sh" ? XTP_MKT_SH_A : XTP_MKT_SZ_A), phost_(api), session_{0}
            {
            }

            ~td_api_t()
            {
                if (session_) phost_->Logout(session_);

                phost_->Release();
            }

            void SubscribePrivateTopic(XTP_TE_RESUME_TYPE tert)
            {
            }

            void SubscribePublicTopic(XTP_TE_RESUME_TYPE tert)
            {
                phost_->SubscribePublicTopic(tert);
            }

            // XTP 下单 / 撤单成功时返回 XTP 编号、失败时返回 0；换成 FTDC 约定：0 表示已发出，非 0 为错误码
            int ReqOrderInsert(struct XTPOrderInsertInfo* pInsertOrderData, int)
            {
                pInsertOrderData->market = market_;
                return phost_->InsertOrder(pInsertOrderData, session_) != 0 ? 0 : last_error();
            }

            int ReqOrderAction(struct XTPOrderCancelInfo* pCancelOrderData, int)
            {
                return phost_->CancelOrder(pCancelOrderData->order_xtp_id, session_) != 0 ? 0 : last_error();
            }

            void Release()
            {
                delete this;
            }

            void Init();
            void RegisterFront(char* pszFrontAddress)
            {
                ip_ = pszFrontAddress;
                if (ip_.substr(0, 6) == "tcp://") ip_ = ip_.substr(6);
                port_ = 6001;
                auto pos = ip_.find(':');
                if (pos != std::string::npos) port_ = stoi(ip_.substr(pos + 1));

                ip_ = ip_.substr(0, pos);
            }

            void RegisterSpi(TraderSpi* pSpi)
            {
                spi_ = pSpi;
                phost_->RegisterSpi(pSpi);
            }

            int ReqUserLogin(login_field_t* pReqUserLoginField, int);

            int QueryPosition(const char* ticker, int request_id)
            {
                return phost_->QueryPosition(ticker, session_, request_id);
            }

            int QueryAsset(int request_id)
            {
                return phost_->QueryAsset(session_, request_id);
            }

            int QueryOrders(const XTPQueryOrderReq* query_param, int request_id)
            {
                return phost_->QueryOrders(query_param, session_, request_id);
            }

        private:
            int last_error()
            {
                const XTPRI* error = phost_->GetApiLastError();
                return (error && error->ErrorID != 0) ? error->ErrorID : -1;
            }

            XTP_MARKET_TYPE market_;
            TraderApi* phost_;
            TraderSpi* spi_;
            std::string ip_;
            int port_;
            std::atomic<uint64_t> session_;   // 登录得到的 session_id：重连线程重新登录时改写，下单线程读
    };

    struct loginrsp_field_t
    {
    };

    class td_spi_t : public TraderSpi
    {
        public:
            virtual void OnFrontConnected() = 0;
            virtual void OnFrontDisconnected(int nReason) = 0;
            virtual void OnRtnOrder(XTPOrderInfo* pOrder) = 0;
            virtual void OnRtnTrade(XTPTradeReport* pTrade) = 0;
            virtual void OnRspUserLogin(loginrsp_field_t* pRspUserLogin, XTPRI* pRspInfo, int nRequestID, bool bIsLast) = 0;
            virtual void OnRspOrderAction(XTPOrderCancelInfo* pInputAction, XTPRI* pRspInfo, int nRequestID, bool bIsLast) = 0;
            virtual void OnRspOrderInsert(XTPOrderInsertInfo* pInputAction, XTPRI* pRspInfo, int nRequestID, bool bIsLast) = 0;

            virtual void OnCancelOrderError(XTPOrderCancelInfo* cancel_info, XTPRI* error_info) final
            {
                static XTPRI noError{};
                if (!error_info) error_info = &noError;

                OnRspOrderAction(cancel_info, error_info, 0, true);
            }

            virtual void OnOrderEvent(XTPOrderInfo* order_info, XTPRI* error_info) final
            {
                if (order_info->order_status != XTP_ORDER_STATUS_INIT && order_info->order_status != XTP_ORDER_STATUS_REJECTED)
                {
                    OnRtnOrder(order_info);
                }
                else
                {
                    XTPRI error{};
                    if (error_info) error = *error_info;

                    // 被拒却没带错误码时补一个，模板才会按拒单处理
                    if (order_info->order_status == XTP_ORDER_STATUS_REJECTED && error.ErrorID == 0) error.ErrorID = -1;
                    XTPOrderInsertInfo info{};
                    info.order_xtp_id = order_info->order_xtp_id;
                    info.order_client_id = order_info->order_client_id;
                    OnRspOrderInsert(&info, &error, 0, true);
                }
            }

            virtual void OnTradeEvent(XTPTradeReport* trade_info)
            {
                OnRtnTrade(trade_info);
            }

            virtual void OnDisconnected(uint64_t session_id, int reason) final
            {
                OnFrontDisconnected(reason);
            }
    };

    void td_api_t::Init()
    {
        static_cast<td_spi_t*>(spi_)->OnFrontConnected();
    }

    // XTP 的 Login 同步连上并登录，成功返回 session_id（0 为失败）；断线后重新登录也走这里，session_id 随之换新
    int td_api_t::ReqUserLogin(login_field_t* pReqUserLoginField, int nRequestID)
    {
        const uint64_t session = phost_->Login(ip_.c_str(), port_, pReqUserLoginField->UserID, pReqUserLoginField->Password, XTP_PROTOCOL_TCP);
        session_ = session;
        static loginrsp_field_t rsp{};
        static XTPRI noError{};
        XTPRI* error = session != 0 ? &noError : phost_->GetApiLastError();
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
} // namespace

class td_exchange_t::exchange_imp_t : private _imp_t
{
   public:
      exchange_imp_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password, const std::string& exchange)
        : _imp_t(ip, broker, user, password, XTP_TERT_RESUME, [broker, exchange]() { return new td_api_t(exchange, stoi(broker)); }, false),
          id_(0)
      {
      }

      exchange_imp_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password, const std::string& exchange, TraderApi* api)
        : _imp_t(ip, broker, user, password, XTP_TERT_RESUME, [exchange, api]() { return new td_api_t(exchange, api); }, false),
          id_(0)
      {
      }

      // 重连线程会调本类的 do_reconnect：先停掉它再析构
      ~exchange_imp_t()
      {
          shutdown();
      }

      using _imp_t::send;
      using _imp_t::shutdown;
      using _imp_t::run;
      using _imp_t::set_session_receptor;

   private:
      // XTP 的 API 断线后不会自己重连。SDK 文档：断线后由用户重新 Login 并更新 session_id，之后收到的数据和断线前连续
      virtual bool needs_reconnect() const override final
      {
          return true;
      }

      // 重新 Login 一次：同步登录，结果经 OnRspUserLogin 推 TD_SESSION
      virtual int do_reconnect(td_api_t*) override final
      {
          return request_login();
      }

      static bool xtp_order_done(XTP_ORDER_STATUS_TYPE status)
      {
          switch (status)
          {
              case XTP_ORDER_STATUS_CANCELED:
              case XTP_ORDER_STATUS_REJECTED:
              case XTP_ORDER_STATUS_ALLTRADED:
              case XTP_ORDER_STATUS_PARTTRADEDNOTQUEUEING:
                  return true;

              default:
                  return false;
          }
      }

      virtual void OnQueryPosition(XTPQueryStkPositionRsp* position, XTPRI* error_info, int request_id, bool is_last) override final
      {
          auto position_data = pending_result<query_position_t>(request_id);
          if (!position_data)
          {
              PLOUTUS_LOGW("[xtp] QueryPosition unknown request_id={}", request_id);
              return;
          }

          if (position && position->total_qty != 0)
          {
              auto p = position_data->add_info();
              p->set_contract(position->ticker);
              p->set_position(position->total_qty);
              p->set_todayposition(position->total_qty);
              p->set_ydposition(0);
              p->set_positioncost(position->avg_price * static_cast<double>(position->total_qty));
              p->set_opencost(position->avg_price);
              p->set_positionprofit(position->unrealized_pnl);
          }

          complete_xtp_query("QueryPosition", request_id, error_info, is_last);
      }

      virtual void OnQueryAsset(XTPQueryAssetRsp* asset, XTPRI* error_info, int request_id, bool is_last) override final
      {
          auto customercapital_data = pending_result<query_customercapital_t>(request_id);
          if (!customercapital_data)
          {
              PLOUTUS_LOGW("[xtp] QueryAsset unknown request_id={}", request_id);
              return;
          }

          if (asset)
          {
              auto data = customercapital_data->add_info();
              data->set_availablecapital(asset->buying_power);
              data->set_marketvalue(asset->total_asset);
          }

          complete_xtp_query("QueryAsset", request_id, error_info, is_last);
      }

      virtual void OnQueryOrder(XTPQueryOrderRsp* order_info, XTPRI* error_info, int request_id, bool is_last) override final
      {
          auto placeorder_data = pending_result<query_placeorder_t>(request_id);
          if (!placeorder_data)
          {
              PLOUTUS_LOGW("[xtp] QueryOrder unknown request_id={}", request_id);
              return;
          }

          if (order_info)
          {
              const int sign = order_info->side == XTP_SIDE_BUY ? 1 : -1;
              auto data = placeorder_data->add_info();
              data->set_contract(order_info->ticker);
              data->set_target_px(order_info->price);
              data->set_target_vo(sign * order_info->quantity);
              data->set_filled_volume(sign * order_info->qty_traded);
              data->set_remain_volume(sign * order_info->qty_left);
              data->set_cancel_volume(sign * (order_info->quantity - order_info->qty_traded - order_info->qty_left));
              data->set_local_id(order_info->order_client_id);
              data->set_exchange_id(std::to_string(order_info->order_xtp_id));
              data->set_done(xtp_order_done(order_info->order_status));
          }

          complete_xtp_query("QueryOrder", request_id, error_info, is_last);
      }

      // 查询应答收尾：最后一包带错误码时记下柜台的错误信息，再交给模板交付
      void complete_xtp_query(const char* name, int request_id, const XTPRI* error_info, bool is_last)
      {
          const int error_id = error_info ? error_info->ErrorID : 0;
          if (is_last && error_id != 0)
          {
              PLOUTUS_LOGW("[xtp] {} ErrorID={} {}", name, error_id, error_info->ErrorMsg);
          }
          complete_query(request_id, is_last, error_id);
      }

      virtual int do_query_action_with_id(query_order_t& query, td_api_t* api, int id) override final
      {
          if (query.kind() == query_order_t::POSITION)
          {
              const std::string& contract = query.contract();
              return api->QueryPosition(contract.empty() ? "" : contract.c_str(), id);
          }

          if (query.kind() == query_order_t::CUSTOMERCAPITAL) return api->QueryAsset(id);

          if (query.kind() == query_order_t::PLACEORDER)
          {
              XTPQueryOrderReq req{};
              const std::string& contract = query.contract();
              if (!contract.empty()) ploutus::utils::copy_field(req.ticker, contract, "ticker");

              return api->QueryOrders(&req, id);
          }

          if (query.kind() == query_order_t::COMMISS)
          {
              PLOUTUS_LOGW("[xtp] COMMISS query is not supported on Td (no XTP TraderApi commission query)");
              return -1;
          }

          if (query.kind() == query_order_t::INSTR)
          {
              PLOUTUS_LOGW("[xtp] INSTR query is not supported on Td; use mkt.Md.XTP QueryAllTickers");
              return -1;
          }

          if (query.kind() == query_order_t::DEPTH)
          {
              PLOUTUS_LOGW("[xtp] DEPTH query is not supported on Td; use mkt.Md.XTP subscription");
              return -1;
          }

          PLOUTUS_LOGW("[xtp] unsupported query kind {} id {}", static_cast<int>(query.kind()), id);
          return -1;
      }

      virtual void do_proto2td_action(const loginrsp_field_t&, const cancel_order_t& from, XTPOrderCancelInfo& to) override final
      {
          to.order_xtp_id = stoll(from.exchange_id());
      }

      virtual std::string do_proto2td_order(const place_order_t& from, XTPOrderInsertInfo& to) override final
      {
          ploutus::utils::copy_field(to.ticker, from.contract(), "ticker");
          to.price_type = XTP_PRICE_LIMIT;
          to.side = do_proto2td_direction(from, XTP_SIDE_BUY, XTP_SIDE_SELL);
          to.price = from.price();
          to.quantity = std::abs(from.volume());
          to.order_client_id = (id_++) % 1000000;
          return std::to_string(to.order_client_id);
      }

      virtual std::string do_get_exch_order_id(const XTPOrderInfo& order) override final
      {
          return std::to_string(order.order_xtp_id);
      }

      virtual std::string do_get_td_place_id(const XTPOrderInsertInfo& order) override final
      {
          return std::to_string(order.order_client_id);
      }

      virtual std::string do_get_td_trade_id(const XTPTradeReport& trade) override final
      {
          return std::to_string(trade.order_client_id);
      }

      virtual std::string do_get_td_order_id(const XTPOrderInfo& order) override final
      {
          return std::to_string(order.order_client_id);
      }

      virtual bool do_td2proto_result(const XTPOrderInsertInfo& order, const XTPRI& resp, order_result_t& result) override final
      {
          result.set_exchange_id(std::to_string(order.order_xtp_id));
          return true;
      }

      virtual bool do_td2proto_result(const XTPTradeReport& trade, order_result_t& result) override final
      {
          return false;
      }

      virtual bool do_td2proto_result(const XTPOrderInfo& order, order_result_t& result) override final
      {
          result.set_price(order.price);
          result.set_volume(order.side == XTP_SIDE_BUY ? order.qty_traded : -order.qty_traded);
          result.set_remain_volume(order.side == XTP_SIDE_BUY ? order.qty_left : -order.qty_left);

          switch(order.order_status)
          {
              case XTP_ORDER_STATUS_ALLTRADED:
                  result.set_status(order_result_t::FILLED);
                  result.set_done(true);
                  break;

              case XTP_ORDER_STATUS_PARTTRADEDNOTQUEUEING:
                  result.set_done(true);
                  [[fallthrough]];
              case XTP_ORDER_STATUS_PARTTRADEDQUEUEING:
                  result.set_status(order_result_t::PARTIAL);
                  break;

              case XTP_ORDER_STATUS_CANCELED:
                  result.set_status(order_result_t::CANCEL);
                  result.set_done(true);
                  break;

              case XTP_ORDER_STATUS_NOTRADEQUEUEING:
                  result.set_status(order_result_t::ACCEPT);
                  break;

              default:
                  return false;
                  break;
          }
          return true;
      }

      std::atomic<uint32_t> id_;
};

void td_exchange_t::send(msg_t& req, std::shared_ptr<receptor_i> recptor)
{
   return impl_->send(req, recptor);
}

td_exchange_t::td_exchange_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password, const std::string& exchange)
  : impl_(std::make_unique<exchange_imp_t>(ip, broker, user, password, exchange))
{
   impl_->run();
}

td_exchange_t::td_exchange_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password, const std::string& exchange, XTP::API::TraderApi* api)
  : impl_(std::make_unique<exchange_imp_t>(ip, broker, user, password, exchange, api))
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

void td_exchange_t::set_session_receptor(const std::shared_ptr<receptor_i>& receptor)
{
    impl_->set_session_receptor(receptor);
}
