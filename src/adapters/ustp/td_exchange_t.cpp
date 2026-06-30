/*
 * 2026 Hvate
 * All rights reserved.
 */
#include "td_exchange_t.h"
#include "USTPFtdcTraderApi.h"
#include <ploutus/exchange/ftdc/td_exchange_imp_t.h>
#include <ploutus/log/logger_t.h>

#include <math.h>

using namespace ustp;
using namespace ploutus::exchange::ftdc;

static const char * const _ustpTDLOG = "[ustpTD]: ";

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
      using _imp_t::run;

   private:
      virtual void OnRspQryInvestorPosition(CUstpFtdcRspInvestorPositionField *pInv, CUstpFtdcRspInfoField *pRspInfo, int nRequestID, bool bIsLast)
      {
          PLOUTUS_LOGD("OnRspQryInvestorPosition back {} {}",nRequestID, bIsLast);
          if(pInv)
          {
              int flag = 1;
              if(pInv->Direction == '1')
              {
                  flag = -1;
              }

              auto bid = position_data->add_info();
              bid->set_contract(pInv->InstrumentID);
              bid->set_ydposition(flag * pInv->YdPosition);
              bid->set_positioncost(pInv->PositionCost);
              bid->set_opencost(pInv->PositionCost);
              bid->set_todayposition(flag * pInv->Position);
          }

          if(bIsLast)
          {
              std::shared_ptr<query_result_impt_t> q(new query_result_impt_t);
              q->type = query_result_impt_t::POSITION;
              q->position = position_data;
              q->id = "USTPPOSITION";
              OnRtnQueryResult(q);
          }   
      }

      virtual std::string do_query_action(query_order_t & query, CUstpFtdcTraderApi *api) override final
      {
          if(query.kind() == query_order_t::POSITION){
              position_data.reset(new query_position_t);
              CUstpFtdcQryInvestorPositionField order = {};
              memset(&order, 0, sizeof(order)); 
              strcpy(order.InstrumentID, query.contract().c_str());
              strcpy(order.InvestorID, user_.c_str());
              strcpy(order.BrokerID, broker_.c_str());
              api->ReqQryInvestorPosition(&order, 0);
              return "USTPPOSITION";
          }
          else
          {
              PLOUTUS_UNREACHABLE("{}: unknown query kind {}", _ustpTDLOG, static_cast<int>(query.kind()));
          }
      }

      virtual void do_proto2td_action(const CUstpFtdcRspUserLoginField &, const cancel_order_t & from, CUstpFtdcOrderActionField  &to) override final
      {
          if (from.local_id())
          {
              std::ostringstream oss;
              oss << std::hex
                  << std::setfill('0')
                  << std::setw(sizeof(TUstpFtdcUserOrderLocalIDType) - 1)
                  << from.local_id();
              strcpy(to.UserOrderLocalID, oss.str().c_str());
          }
          to.ActionFlag = USTP_FTDC_AF_Delete;
          strcpy(to.OrderSysID, from.exchange_id().c_str());
          strcpy(to.ExchangeID, exchange_.c_str());

          if (investor_.empty())
          {
              strcpy(to.InvestorID, to.UserID + strlen(to.BrokerID));
	      }
	      else
	      {
              strcpy(to.InvestorID, investor_.c_str());
	      }

          {
              std::ostringstream oss;
              oss << std::hex
                  << std::setfill('0')
                  << std::setw(sizeof(TUstpFtdcUserOrderLocalIDType) - 1)
                  << calendar_time_t::local_time().nano_since_epoch();
              strcpy(to.UserOrderActionLocalID, oss.str().c_str());
          }

          PLOUTUS_LOGD(
                  "Send CUstpFtdcOrderActionField: ("
                  "{} {} {} {} {} {} {} {} {} {} {}).",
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

      virtual std::string do_proto2td_order(const place_order_t & from, CUstpFtdcInputOrderField & to) override final
      {
          strcpy(to.InstrumentID, from.contract().c_str());
          if (investor_.empty())
          {
              strcpy(to.InvestorID, to.UserID + strlen(to.BrokerID));
          }
          else
          {
              strcpy(to.InvestorID, investor_.c_str());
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

          std::ostringstream oss;
          oss << std::hex
              << std::setfill('0')
              << std::setw(sizeof(TUstpFtdcUserOrderLocalIDType) - 1)
              << calendar_time_t::local_time().nano_since_epoch();
          strcpy(to.UserOrderLocalID, oss.str().c_str());
          strcpy(to.ExchangeID, exchange_.c_str());
          return oss.str();
      }

      virtual bool do_handle_action() override final
      {
          return true;
      }

      virtual std::string do_get_exch_order_id(const CUstpFtdcOrderField & order) override final
      {
          return order.OrderSysID;
      }

      virtual std::string do_get_td_place_id(const CUstpFtdcInputOrderField & order) override final
      {
          return order.UserOrderLocalID;
      }

      virtual std::string do_get_td_trade_id(const CUstpFtdcTradeField & trade) override final
      {
          return trade.UserOrderLocalID;
      }

      virtual std::string do_get_td_order_id(const CUstpFtdcOrderField & order) override final
      {
          return order.UserOrderLocalID;
      }

      virtual std::string do_get_td_order_id(const CUstpFtdcOrderActionField & action) override final
      {
          return action.UserOrderLocalID;
      }

      virtual bool do_td2proto_result(const CUstpFtdcOrderActionField & order, const CUstpFtdcRspInfoField & resp, order_result_t & result) override final
      {
          if (resp.ErrorID != 0)
          {
              result.set_status(order_result_t::CANCEL);
              if (result.status() == order_result_t::NEW)
              {
                  result.set_status(order_result_t::REJECT);
              }

              result.set_cancel(result.remain_volume());
              result.set_cancel_volume(
                      result.cancel_volume() + result.remain_volume());
              result.set_remain_volume(0);
              result.set_done(true);
              return true;
          }
          return false;
      }

      virtual bool do_td2proto_result(const CUstpFtdcInputOrderField & order, const CUstpFtdcRspInfoField & resp, order_result_t & result) override final
      {
          PLOUTUS_LOGD(
                  "Receive place_order response:"
                  "CUstpFtdcInputOrderField("
                  "{} {} {} {} {} {} {} {} {} {}"
                  "{} {} {} {} {} {} {} {} {} {}"
                  "{} {} {} {}) "
                  "& CUstpFtdcRspInfoField({} {}).",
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
                  resp.ErrorID,
                  resp.ErrorMsg);
          result.set_exchange_id(order.OrderSysID);
          return true;
      }

      virtual bool do_td2proto_result(const CUstpFtdcTradeField & trade, order_result_t & result) override final
      {
          PLOUTUS_LOGD(
                  "Receive trade_result response: "
                  "CUstpFtdcTradeField("
                  "{} {} {} {} {} {} {} {} {} {} {} "
                  "{} {} {} {} {} {} {} {} {} {}).",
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

      virtual bool do_td2proto_result(const CUstpFtdcOrderField & order, order_result_t & result) override final
      {
          PLOUTUS_LOGD(
                  "Receive order_status response:"
                  "CUstpFtdcOrderField("
                  "{} {} {} {} {} {} {} {} {} {} "
                  "{} {} {} {} {} {} {} {} {} {} "
                  "{} {} {} {} {} {} {} {} {} {} "
                  "{} {} {} {} {} {}).",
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

      exchange_imp_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password, const std::string& exchange, const std::string& investor, CUstpFtdcTraderApi *phost)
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
      std::shared_ptr<query_position_t> position_data;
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
