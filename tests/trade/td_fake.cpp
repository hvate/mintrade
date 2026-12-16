/*
 * Fake trade adapter for unit tests.
 */

#include "td_fake.h"
#include <ploutus/exchange/ftdc/td_exchange_imp_t.h>

using namespace std;
using namespace fake;
using namespace ploutus::exchange::ftdc;

namespace
{
     struct req_login_t
     {
         char BrokerID[20];
         char UserID[20];
         char Password[20];
     };
     struct rsp_login_t
     {
     };
     struct rsp_t
     {
         int ErrorID;
         char ErrorMsg[20];
     };
     struct order_t
     {
         char BrokerID[20];
         char InvestorID[20];
         char UserID[20];
         uint64_t UserOrderLocalID;
     };
     struct action_t
     {
         char BrokerID[20];
         char InvestorID[20];
         char UserID[20];
         uint64_t UserOrderLocalID;
         char OrderSysID[20];
     };
     struct order_status_t
     {
         uint64_t UserOrderLocalID;
         int Status;
         uint64_t VolumeTraded;
         bool Done;
     };
     struct trade_t
     {
         uint64_t UserOrderLocalID;
         uint64_t TradeVolume;
         double TradePrice;
     };
     class spi_t
     {
         public:
             virtual ~spi_t()
             {
             }

             virtual void OnFrontConnected() = 0;
             virtual void OnFrontDisconnected(int) = 0;
             virtual void OnRspUserLogin(
                     rsp_login_t* pRspUserLogin,
                     rsp_t* pRspInfo,
                     int,
                     bool) = 0;
             virtual void OnRspOrderAction(
                     action_t*,
                     rsp_t* pRspInfo,
                     int,
                     bool) = 0;
             virtual void OnRspOrderInsert(
                     order_t* order,
                     rsp_t* pRspInfo,
                     int,
                     bool) = 0;
             virtual void OnRtnTrade(trade_t*) = 0;
             virtual void OnRtnOrder(order_status_t*) = 0;
     };
     class api_t
     {
         public:
             int ReqUserLogin(req_login_t*, int)
             {
                 return 0;
             }

             void RegisterSpi(spi_t* spi)
             {
                 spi_ = spi;
             }

             void RegisterFront(char*)
             {
             }

             void SubscribePrivateTopic(int)
             {
             }

             void SubscribePublicTopic(int)
             {
             }

             int ReqOrderInsert(order_t* order, int)
             {
                 rsp_t rsp = {};
                 spi_->OnRspOrderInsert(order, &rsp, 0, false);
                 return 0;
             }

             int ReqOrderAction(action_t* act, int)
             {
                 rsp_t rsp = {};
                 spi_->OnRspOrderAction(act, &rsp, 0, false);
                 return 0;
             }

             void Init()
             {
                 rsp_login_t rsp_login = {};
                 rsp_t rsp = {};
                 spi_->OnRspUserLogin(&rsp_login, &rsp, 0, false);
             }

             void Release()
             {
                 delete this;
             }
         private:
             spi_t* spi_;
     };
    typedef td_exchange_imp_t<
       api_t,
       spi_t,
       req_login_t,
       rsp_login_t,
       order_t,
       action_t,
       order_status_t,
       trade_t,
       rsp_t> _imp_t;

} // namespace

class td_exchange_t::exchange_imp_t : private _imp_t
{
   public:
      exchange_imp_t()
        : _imp_t("", "", "", "", 0, new api_t, false)
      {
      }

      void on_order(uint64_t id, int status, uint64_t volume, bool done)
      {
          order_status_t order =
          {
              id,
              status,
              volume,
              done
          };
          OnRtnOrder(&order);
      }

      void on_trade(uint64_t id, uint64_t volume, double price)
      {
          trade_t trade =
          {
              id,
              volume,
              price
          };
          OnRtnTrade(&trade);
      }
      using _imp_t::send;
      using _imp_t::run;
   private:
      virtual void do_proto2td_action(
              const rsp_login_t&,
              const cancel_order_t& from,
              action_t& to) override final
      {
          if (from.local_id()) to.UserOrderLocalID = from.local_id();
      }
      virtual string do_proto2td_order(
              const place_order_t& from,
              order_t& to) override final
      {
          static uint64_t id = 0;
          to.UserOrderLocalID = id++;
          return std::to_string(to.UserOrderLocalID);
      }
      virtual string do_get_exch_order_id(
              const order_status_t& order) override final
      {
          return std::to_string(order.UserOrderLocalID);
      }
      virtual string do_get_td_place_id(
              const order_t& order) override final
      {
          return std::to_string(order.UserOrderLocalID);
      }
      virtual string do_get_td_trade_id(
              const trade_t& trade) override final
      {
          return std::to_string(trade.UserOrderLocalID);
      }
      virtual string do_get_td_order_id(
              const order_status_t& order) override final
      {
          return std::to_string(order.UserOrderLocalID);
      }
      virtual bool do_td2proto_result(
              const order_t& order,
              const rsp_t& resp,
              order_result_t& result) override final
      {
          return true;
      }
      virtual bool do_td2proto_result(
              const trade_t& trade,
              order_result_t& result) override final
      {
          result.set_volume(trade.TradeVolume);
          result.set_price(trade.TradePrice);
          return true;
      }
      virtual bool do_td2proto_result(
              const order_status_t& order,
              order_result_t& result) override final
      {
          result.set_volume(order.VolumeTraded);
          result.set_status(order_result_t::status_t(order.Status));
          result.set_done(order.Done);
          return true;
      }
};

void td_exchange_t::send(msg_t& req, shared_ptr<receptor_i> recptor)
{
   return impl_->send(req, recptor);
}

td_exchange_t::td_exchange_t():
   impl_(new exchange_imp_t())
{
   impl_->run();
}

td_exchange_t::~td_exchange_t()
{
}

void td_exchange_t::on_order(uint64_t id, int status, uint64_t volume, bool done)
{
    impl_->on_order(id, status, volume, done);
}

void td_exchange_t::on_trade(uint64_t id, uint64_t volume, double price)
{
    impl_->on_trade(id, volume, price);
}
