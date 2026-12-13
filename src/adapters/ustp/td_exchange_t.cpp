/*
 * 2026 Hvate
 * All rights reserved.
 */
#include <ploutus/utils/cstr_copy.h>
#include "td_exchange_t.h"
#include "USTPFtdcTraderApi.h"
#include "ploutus/log/logger_t.h"
#include "ploutus/exchange/ftdc/td_exchange_imp_t.h"

#include <math.h>

using namespace ustp;
using namespace ploutus::exchange::ftdc;

namespace
{
   typedef td_exchange_imp_t<
      CUstpFtdcTraderApi,
      CUstpFtdcTraderSpi,
      CUstpFtdcReqUserLoginField,
      CUstpFtdcRspUserLoginField,
      CUstpFtdcInputOrderField,
      CUstpFtdcOrderActionField,
      CUstpFtdcOrderField,
      CUstpFtdcTradeField,
      CUstpFtdcRspInfoField> _imp_t;
} // namespace

class td_exchange_t::exchange_imp_t : private _imp_t
{
   public:
      exchange_imp_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password, const std::string& exchange, const std::string& investor)
        : exchange_imp_t(ip, broker, user, password, exchange, investor, CUstpFtdcTraderApi::CreateFtdcTraderApi())
      {
      }
      using _imp_t::send;
      using _imp_t::shutdown;
      using _imp_t::run;
      using _imp_t::set_session_receptor;

      virtual void OnRspQryInvestorPosition(CUstpFtdcRspInvestorPositionField* pInv, CUstpFtdcRspInfoField* pRspInfo, int nRequestID, bool bIsLast)
      {
          PLOUTUS_LOGD("[ustp] OnRspQryInvestorPosition request_id={} is_last={}", nRequestID, bIsLast);
          auto position = pending_result<query_position_t>(nRequestID);
          if (!position)
          {
              PLOUTUS_LOGW("[ustp][query] QryInvestorPosition unknown request_id={}", nRequestID);
              return;
          }

          if (pInv)
          {
              int flag = 1;
              if(pInv->Direction == '1')
              {
                  flag = -1;
              }

              auto bid = position->add_info();
              bid->set_contract(pInv->InstrumentID);
              bid->set_ydposition(flag * pInv->YdPosition);
              bid->set_positioncost(pInv->PositionCost);
              bid->set_opencost(pInv->PositionCost);
              bid->set_todayposition(flag * pInv->Position);
          }

          const int error_id = pRspInfo ? pRspInfo->ErrorID : 0;
          if (bIsLast && error_id != 0)
          {
              PLOUTUS_LOGW("[ustp][query] QryInvestorPosition failed error_id={} error_msg={}", error_id, pRspInfo->ErrorMsg);
          }
          complete_query(nRequestID, bIsLast, error_id);
      }

      // 只支持持仓查询；结果缓冲由模板按请求号建好，应答按请求号追加
      virtual int do_query_action_with_id(query_order_t& query, CUstpFtdcTraderApi* api, int id) override final
      {
          if (query.kind() != query_order_t::POSITION)
          {
              PLOUTUS_LOGW("[ustp][query] unsupported kind={} id={}", static_cast<int>(query.kind()), id);
              return -1;
          }

          CUstpFtdcQryInvestorPositionField order = {};
          ploutus::utils::copy_field(order.InstrumentID, query.contract(), "InstrumentID");
          ploutus::utils::copy_cstr(order.InvestorID, user_);
          ploutus::utils::copy_cstr(order.BrokerID, broker_);
          return api->ReqQryInvestorPosition(&order, id);
      }

      // 本地报单号：纳秒时间戳的 16 进制，左补 0 到字段宽度。与 do_get_local_id 成对
      static std::string format_local_id(uint64_t id)
      {
          std::ostringstream oss;
          oss << std::hex
              << std::setfill('0')
              << std::setw(sizeof(TUstpFtdcUserOrderLocalIDType) - 1)
              << id;
          return oss.str();
      }

      // UserOrderLocalID → local_id：按 16 进制解析（按 10 进制会把不同单号解析成同一个数）
      virtual uint64_t do_get_local_id(const std::string& td_order_id) override final
      {
          return std::strtoull(td_order_id.c_str(), nullptr, 16);
      }

      virtual void do_proto2td_action(const CUstpFtdcRspUserLoginField&, const cancel_order_t& from, CUstpFtdcOrderActionField& to) override final
      {
          if (from.local_id())
          {
              ploutus::utils::copy_cstr(to.UserOrderLocalID, format_local_id(from.local_id()));
          }
          to.ActionFlag = USTP_FTDC_AF_Delete;
          ploutus::utils::copy_field(to.OrderSysID, from.exchange_id(), "OrderSysID");
          ploutus::utils::copy_cstr(to.ExchangeID, exchange_);

          if (investor_.empty())
          {
              ploutus::utils::copy_cstr(to.InvestorID, to.UserID + strlen(to.BrokerID));
	      }
	      else
	      {
              ploutus::utils::copy_cstr(to.InvestorID, investor_);
	      }

          ploutus::utils::copy_cstr(to.UserOrderActionLocalID, format_local_id(calendar_time_t::local_time().nano_since_epoch()));

          PLOUTUS_LOGD(
                  "[ustp] Send CUstpFtdcOrderActionField: ("
                  "{} {} {} {} {} {} {} {} {} {} {})",
                  to.ExchangeID,
                  to.OrderSysID,
                  to.BrokerID,
                  to.InvestorID,
                  to.UserID,
                  to.UserOrderActionLocalID,
                  to.UserOrderLocalID,
                  to.ActionFlag,
                  to.LimitPrice,
                  to.VolumeChange,
                  to.BusinessLocalID);
      }

      virtual std::string do_proto2td_order(const place_order_t& from, CUstpFtdcInputOrderField& to) override final
      {
          ploutus::utils::copy_field(to.InstrumentID, from.contract(), "InstrumentID");
          if (investor_.empty())
          {
              ploutus::utils::copy_cstr(to.InvestorID, to.UserID + strlen(to.BrokerID));
          }
          else
          {
              ploutus::utils::copy_cstr(to.InvestorID, investor_);
          }

          const double ZERO = 0.0;
          to.OrderPriceType = USTP_FTDC_OPT_LimitPrice;
          to.Direction = do_proto2td_direction(from, USTP_FTDC_D_Buy, USTP_FTDC_D_Sell);
          to.OffsetFlag = do_proto2td_offsetflag(from, USTP_FTDC_OF_Open, USTP_FTDC_OF_Close, USTP_FTDC_OF_CloseToday, USTP_FTDC_OF_CloseYesterday);
          to.HedgeFlag = USTP_FTDC_CHF_Speculation;
          to.LimitPrice = from.price();
          to.Volume = std::abs(from.volume());
          to.TimeCondition = do_proto2td_timecond(from, USTP_FTDC_TC_IOC, USTP_FTDC_TC_GFD);
          to.VolumeCondition = USTP_FTDC_VC_AV;
          to.MinVolume = ZERO;
          to.StopPrice = ZERO;
          to.ForceCloseReason = USTP_FTDC_FCR_NotForceClose;
          to.IsAutoSuspend = 0;

          const std::string local_id = format_local_id(calendar_time_t::local_time().nano_since_epoch());
          ploutus::utils::copy_cstr(to.UserOrderLocalID, local_id);
          ploutus::utils::copy_cstr(to.ExchangeID, exchange_);
          return local_id;
      }

      virtual bool do_handle_action() override final
      {
          return true;
      }

      virtual std::string do_get_exch_order_id(const CUstpFtdcOrderField& order) override final
      {
          return order.OrderSysID;
      }

      virtual std::string do_get_td_place_id(const CUstpFtdcInputOrderField& order) override final
      {
          return order.UserOrderLocalID;
      }

      virtual std::string do_get_td_trade_id(const CUstpFtdcTradeField& trade) override final
      {
          return trade.UserOrderLocalID;
      }

      virtual std::string do_get_td_order_id(const CUstpFtdcOrderField& order) override final
      {
          return order.UserOrderLocalID;
      }

      virtual std::string do_get_td_order_id(const CUstpFtdcOrderActionField& action) override final
      {
          return action.UserOrderLocalID;
      }

      virtual bool do_td2proto_result(const CUstpFtdcOrderActionField& order, const CUstpFtdcRspInfoField& resp, order_result_t& result) override final
      {
          if (resp.ErrorID != 0)
          {
              if (result.status() == order_result_t::NEW)
              {
                  result.set_status(order_result_t::REJECT);
              }
              else
              {
                result.set_status(order_result_t::CANCEL);
              }

              result.set_cancel(result.remain_volume());
              result.set_cancel_volume(result.cancel_volume() + result.remain_volume());
              result.set_remain_volume(0);
              result.set_done(true);
              return true;
          }
          return false;
      }

      virtual bool do_td2proto_result(const CUstpFtdcInputOrderField& order, const CUstpFtdcRspInfoField& resp, order_result_t& result) override final
      {
          PLOUTUS_LOGD("[ustp] Receive place_order response: CUstpFtdcInputOrderField({} {} {} {} {} "
            "{} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {}) & CUstpFtdcRspInfoField({} {})",
            order.BrokerID, order.ExchangeID, order.OrderSysID, order.InvestorID, order.UserID, order.InstrumentID,
            order.UserOrderLocalID, order.OrderPriceType, order.Direction, order.OffsetFlag, order.HedgeFlag, order.LimitPrice,
            order.Volume, order.TimeCondition, order.GTDDate, order.VolumeCondition, order.MinVolume, order.StopPrice, order.ForceCloseReason,
            order.IsAutoSuspend, order.BusinessUnit, order.UserCustom, order.BusinessLocalID, order.ActionDay, resp.ErrorID, resp.ErrorMsg);
          result.set_exchange_id(order.OrderSysID);
          return true;
      }

      virtual bool do_td2proto_result(const CUstpFtdcTradeField& trade, order_result_t& result) override final
      {
          PLOUTUS_LOGD(
                  "[ustp] Receive trade_result response: "
                  "CUstpFtdcTradeField("
                  "{} {} {} {} {} {} {} {} {} {} {} "
                  "{} {} {} {} {} {} {} {} {} {})",
                  trade.BrokerID,
                  trade.ExchangeID,
                  trade.TradingDay,
                  trade.ParticipantID,
                  trade.SeatID,
                  trade.InvestorID,
                  trade.ClientID,
                  trade.UserID,
                  trade.TradeID,
                  trade.OrderSysID,
                  trade.UserOrderLocalID,
                  trade.InstrumentID,
                  trade.Direction,
                  trade.OffsetFlag,
                  trade.HedgeFlag,
                  trade.TradePrice,
                  trade.TradeVolume,
                  trade.TradeTime,
                  trade.ClearingPartID,
                  trade.BusinessLocalID,
                  trade.ActionDay);
          auto volume = trade.Direction == USTP_FTDC_D_Buy ? trade.TradeVolume : -trade.TradeVolume;
          result.set_volume(volume);
          result.set_cancel(0);
          result.set_price(trade.TradePrice);
          result.set_remain_volume(result.remain_volume() - volume);
          result.set_filled_volume(result.filled_volume() + volume);
          if (result.remain_volume() == 0)
          {
              result.set_done(true);
              if (result.cancel_volume() == 0)
              {
                  result.set_status(order_result_t::FILLED);
              }
              else
              {
                  result.set_status(order_result_t::PARTIAL);
              }
          }
          return true;
      }

      virtual bool do_td2proto_result(const CUstpFtdcOrderField& order, order_result_t& result) override final
      {
          PLOUTUS_LOGD(
                  "[ustp] Receive order_status response:"
                  "CUstpFtdcOrderField("
                  "{} {} {} {} {} {} {} {} {} {} "
                  "{} {} {} {} {} {} {} {} {} {} "
                  "{} {} {} {} {} {} {} {} {} {} "
                  "{} {} {} {} {} {})",
                  order.BrokerID,
                  order.ExchangeID,
                  order.OrderSysID,
                  order.InvestorID,
                  order.UserID,
                  order.InstrumentID,
                  order.UserOrderLocalID,
                  order.OrderPriceType,
                  order.Direction,
                  order.OffsetFlag,
                  order.HedgeFlag,
                  order.LimitPrice,
                  order.Volume,
                  order.TimeCondition,
                  order.GTDDate,
                  order.VolumeCondition,
                  order.MinVolume,
                  order.StopPrice,
                  order.ForceCloseReason,
                  order.IsAutoSuspend,
                  order.BusinessUnit,
                  order.UserCustom,
                  order.BusinessLocalID,
                  order.ActionDay,
                  order.TradingDay,
                  order.ParticipantID,
                  order.ClientID,
                  order.SeatID,
                  order.InsertTime,
                  order.OrderLocalID,
                  order.OrderSource,
                  order.OrderStatus,
                  order.CancelTime,
                  order.CancelUserID,
                  order.VolumeTraded,
                  order.VolumeRemain);
          signed sign = order.Direction == USTP_FTDC_D_Buy ? 1 : -1;
          result.set_status(order_result_t::PARTIAL);
          result.set_done(false);
          result.set_volume(0);
          result.set_cancel(0);

          switch(order.OrderStatus)
          {
              case USTP_FTDC_OS_Canceled:
                  if (order.VolumeTraded == 0)
                  {
                      //CANCELLED and NO FILLED
                      result.set_status(order_result_t::CANCEL);
                      result.set_cancel(order.VolumeRemain * sign);
                      result.set_cancel_volume(order.VolumeRemain * sign);
                      result.set_remain_volume(0);
                      result.set_done(true);
                      break;
                  }
                  else
                  {
                      // In practice, SHFE send CANCEL msg when IOC order is partially filled
                      // We ignore VolumeTraded since TRADE message should take care of it later
                      result.set_cancel(order.VolumeRemain * sign);
                      result.set_cancel_volume(result.cancel_volume() + result.cancel());
                      result.set_remain_volume(result.remain_volume() - result.cancel());
                      break;
                  }
              case USTP_FTDC_OS_PartTradedNotQueueing:
                  // We don't set done as true
                  // since a TRADE message should end this order
                  // otherwise, order result will be deleted in TD
                  // and we will miss the TRADE messsage
                  result.set_remain_volume(order.VolumeTraded * sign);
                  result.set_cancel_volume(order.VolumeRemain * sign);
                  result.set_cancel(order.VolumeRemain * sign);
                  break;
              case USTP_FTDC_OS_NoTradeNotQueueing:
                  result.set_status(order_result_t::CANCEL);
                  result.set_cancel(order.VolumeRemain * sign);
                  result.set_cancel_volume(order.VolumeRemain * sign);
                  result.set_remain_volume(0);
                  result.set_done(true);
                  break;
              case USTP_FTDC_OS_AllTraded:
              case USTP_FTDC_OS_PartTradedQueueing:
                  return false;
              default:
                  break;
          }
          return true;
      }

      exchange_imp_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password, const std::string& exchange, const std::string& investor, CUstpFtdcTraderApi* phost)
        : _imp_t(ip, broker, user, password, USTP_TERT_RESUME, phost, false),
          exchange_(exchange),
          investor_(investor),
          user_(user),
          broker_(broker)
      {
      }

   private:
      std::string exchange_;
      std::string investor_;
      std::string user_;
      std::string broker_;
};

void td_exchange_t::send(msg_t& req, std::shared_ptr<receptor_i> recptor)
{
   return impl_->send(req, recptor);
}

td_exchange_t::td_exchange_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password, const std::string& exchange, const std::string& investor)
  : impl_(std::make_unique<exchange_imp_t>(ip, broker, user, password, exchange, investor))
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
