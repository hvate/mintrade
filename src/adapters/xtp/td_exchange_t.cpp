/*
 * 2026 Hvate
 * All rights reserved.
 */

#include <ploutus/utils/cstr_copy.h>
#include "td_exchange_t.h"
#include "xtp_trader_api.h"
#include "ploutus/exchange/ftdc/td_exchange_imp_t.h"

#include <map>
#include <mutex>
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
                if (ip_.substr(0, 6) == "tcp://")
                {
                    ip_ = ip_.substr(6);
                }
                port_ = 6001;
                auto pos = ip_.find(':');
                if (pos != std::string::npos)
                {
                    port_ = stoi(ip_.substr(pos + 1));
                }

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
            uint64_t session_;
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
                if (!error_info)
                {
                    error_info = &noError;
                }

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
                    XTPRI error;
                    if (!error_info)
                    {
                        error = *error_info;
                    }

                    if (order_info->order_status == XTP_ORDER_STATUS_REJECTED && error.ErrorID != 0)
                    {
                        error.ErrorID = -1;
                    }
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

    int td_api_t::ReqUserLogin(login_field_t* pReqUserLoginField, int nRequestID)
    {
        session_ = phost_->Login(ip_.c_str(), port_, pReqUserLoginField->UserID, pReqUserLoginField->Password, XTP_PROTOCOL_TCP);
        static loginrsp_field_t rsp{};
        static XTPRI noError{};
        XTPRI* error = session_ != 0 ? &noError : phost_->GetApiLastError();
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
      using _imp_t::send;
      using _imp_t::shutdown;
      using _imp_t::run;

   private:
      static bool xtp_order_done(XTP_ORDER_STATUS_TYPE status)
      {
          switch (status)
          {
              case XTP_ORDER_STATUS_ALLTRADED:
              case XTP_ORDER_STATUS_PARTTRADEDNOTQUEUEING:
              case XTP_ORDER_STATUS_CANCELED:
              case XTP_ORDER_STATUS_REJECTED:
                  return true;
              default:
                  return false;
          }
      }

      virtual void OnQueryPosition(XTPQueryStkPositionRsp* position, XTPRI* error_info, int request_id, bool is_last) override final
      {
          auto position_data = find_pending_position(request_id);
          if (!position_data)
          {
              PLOUTUS_LOGW("[xtp] QueryPosition unknown request_id={}", request_id);
              if (is_last && error_info && error_info->ErrorID != 0)
              {
                  fail_query_rsp(request_id, error_info->ErrorID);
              }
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

          if (!is_last)
          {
              return;
          }

          position_data = take_pending_position(request_id);
          if (error_info && error_info->ErrorID != 0)
          {
              PLOUTUS_LOGW("[xtp] QueryPosition ErrorID={} {}", error_info->ErrorID, error_info->ErrorMsg);
              fail_query_rsp(request_id, error_info->ErrorID);
              return;
          }

          position_data->set_succeed(true);
          std::shared_ptr<query_result_impt_t> q(new query_result_impt_t);
          q->type = query_result_impt_t::POSITION;
          q->position = position_data;
          q->id = std::to_string(request_id);
          OnRtnQueryResult(q);
      }

      virtual void OnQueryAsset(XTPQueryAssetRsp* asset, XTPRI* error_info, int request_id, bool is_last) override final
      {
          auto customercapital_data = find_pending_customercapital(request_id);
          if (!customercapital_data)
          {
              PLOUTUS_LOGW("[xtp] QueryAsset unknown request_id={}", request_id);
              if (is_last && error_info && error_info->ErrorID != 0)
              {
                  fail_query_rsp(request_id, error_info->ErrorID);
              }
              return;
          }

          if (asset)
          {
              auto data = customercapital_data->add_info();
              data->set_availablecapital(asset->buying_power);
              data->set_marketvalue(asset->total_asset);
          }

          if (!is_last)
          {
              return;
          }

          customercapital_data = take_pending_customercapital(request_id);
          if (error_info && error_info->ErrorID != 0)
          {
              PLOUTUS_LOGW("[xtp] QueryAsset ErrorID={} {}", error_info->ErrorID, error_info->ErrorMsg);
              fail_query_rsp(request_id, error_info->ErrorID);
              return;
          }

          customercapital_data->set_succeed(true);
          std::shared_ptr<query_result_impt_t> q(new query_result_impt_t);
          q->type = query_result_impt_t::CUSTOMERCAPITAL;
          q->customercapital = customercapital_data;
          q->id = std::to_string(request_id);
          OnRtnQueryResult(q);
      }

      virtual void OnQueryOrder(XTPQueryOrderRsp* order_info, XTPRI* error_info, int request_id, bool is_last) override final
      {
          auto placeorder_data = find_pending_placeorder(request_id);
          if (!placeorder_data)
          {
              PLOUTUS_LOGW("[xtp] QueryOrder unknown request_id={}", request_id);
              if (is_last && error_info && error_info->ErrorID != 0)
              {
                  fail_query_rsp(request_id, error_info->ErrorID);
              }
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

          if (!is_last)
          {
              return;
          }

          placeorder_data = take_pending_placeorder(request_id);
          if (error_info && error_info->ErrorID != 0)
          {
              PLOUTUS_LOGW("[xtp] QueryOrder ErrorID={} {}", error_info->ErrorID, error_info->ErrorMsg);
              fail_query_rsp(request_id, error_info->ErrorID);
              return;
          }

          std::shared_ptr<query_result_impt_t> q(new query_result_impt_t);
          q->type = query_result_impt_t::PLACEORDER;
          q->placeorder = placeorder_data;
          q->id = std::to_string(request_id);
          OnRtnQueryResult(q);
      }

      virtual int do_query_action_with_id(query_order_t& query, td_api_t* api, int id) override final
      {
          if (query.kind() == query_order_t::POSITION)
          {
              put_pending_position(id, std::make_shared<query_position_t>());
              const std::string& contract = query.contract();
              return api->QueryPosition(contract.empty() ? "" : contract.c_str(), id);
          }

          if (query.kind() == query_order_t::CUSTOMERCAPITAL)
          {
              put_pending_customercapital(id, std::make_shared<query_customercapital_t>());
              return api->QueryAsset(id);
          }

          if (query.kind() == query_order_t::PLACEORDER)
          {
              put_pending_placeorder(id, std::make_shared<query_placeorder_t>());
              XTPQueryOrderReq req{};
              const std::string& contract = query.contract();
              if (!contract.empty())
              {
                  ploutus::utils::copy_field(req.ticker, contract, "ticker");
              }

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

      virtual void clear_pending_query_context(int request_id) override
      {
          erase_pending_query(request_id);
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

      std::map<int, std::shared_ptr<query_position_t>> pending_position_;
      std::map<int, std::shared_ptr<query_placeorder_t>> pending_placeorder_;
      std::map<int, std::shared_ptr<query_customercapital_t>> pending_customercapital_;

      void erase_pending_query(int id)
      {
          std::unique_lock<std::mutex> lock(mutex_);
          pending_position_.erase(id);
          pending_placeorder_.erase(id);
          pending_customercapital_.erase(id);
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

      void put_pending_customercapital(int id, std::shared_ptr<query_customercapital_t> buf)
      {
          std::unique_lock<std::mutex> lock(mutex_);
          pending_customercapital_[id] = std::move(buf);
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

      std::shared_ptr<query_customercapital_t> find_pending_customercapital(int id)
      {
          std::unique_lock<std::mutex> lock(mutex_);
          auto it = pending_customercapital_.find(id);
          return it == pending_customercapital_.end() ? nullptr : it->second;
      }

      std::shared_ptr<query_position_t> take_pending_position(int id)
      {
          std::unique_lock<std::mutex> lock(mutex_);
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
          std::unique_lock<std::mutex> lock(mutex_);
          auto it = pending_placeorder_.find(id);
          if (it == pending_placeorder_.end())
          {
              return nullptr;
          }
          auto buf = it->second;
          pending_placeorder_.erase(it);
          return buf;
      }

      std::shared_ptr<query_customercapital_t> take_pending_customercapital(int id)
      {
          std::unique_lock<std::mutex> lock(mutex_);
          auto it = pending_customercapital_.find(id);
          if (it == pending_customercapital_.end())
          {
              return nullptr;
          }
          auto buf = it->second;
          pending_customercapital_.erase(it);
          return buf;
      }

      std::mutex mutex_;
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

td_exchange_t::~td_exchange_t()
{
}

void td_exchange_t::shutdown()
{
    impl_->shutdown();
}
