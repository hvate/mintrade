/*
 * Fake td adapter for strategy unit tests.
 */

#include "td_fake.h"
#include <ploutus/exchange/ftdc/td_exchange_imp_t.h>
#include <sstream>
#include <string>
#include <cmath>
#include <map>
#include <mutex>
#include <queue>

using namespace ploutus::exchange::ftdc;
using namespace strategy::fake;
using namespace ploutus::protobuf;
using namespace std;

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
         int64_t VolumeTraded;
         int64_t cancel;
         double price;
         int64_t filled_volume;
         int64_t cancel_volume;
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
      exchange_imp_t(bool auto_accept)
        : _imp_t("", "", "", "", 0, new api_t, false),
          auto_accept_(auto_accept),
          id_{}
      {
      }
      void on_order(
              uint64_t id,
              int status,
              int64_t filled_volume,
              bool done)
      {
          order_status_t order =
          {
              id,
              status,
              filled_volume,
              0,
              0,
              filled_volume,
              0,
              done
          };
          OnRtnOrder(&order);
      }
      void on_order(
              uint64_t id,
              int status,
              int64_t volume,
              int64_t cancel,
              double price,
              bool done)
      {
          order_status_t order =
          {
              id,
              status,
              volume,
              cancel,
              price,
              cumulative_traded_[id] += volume,
              cumulative_cancel_[id] += cancel,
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

      void send(msg_t& msg, shared_ptr<receptor_i> recptor)
      {
          _imp_t::send(msg, recptor);
          // FAST 策略在后台线程下单，测试主线程同时 dequeue，队列要加锁。
          std::lock_guard<std::mutex> lock(queue_mutex_);
          if (msg.type == msg_t::PLC_ORD)
          {
              places_.push(*static_cast<place_order_t*>(msg.buf));
          }
          else if (msg.type == msg_t::ABT_ORD)
          {
              aborts_.push(*static_cast<cancel_order_t*>(msg.buf));
          }
      }

      bool dequeue(place_order_t& place)
      {
          std::lock_guard<std::mutex> lock(queue_mutex_);
          if (places_.size())
          {
              place = places_.front();
              places_.pop();
              return true;
          }
          return false;
      }

      bool dequeue(cancel_order_t& abort)
      {
          std::lock_guard<std::mutex> lock(queue_mutex_);
          if (aborts_.size())
          {
              abort = aborts_.front();
              aborts_.pop();
              return true;
          }
          return false;
      }
      uint64_t order_id(int32_t logical_id)
      {
          std::lock_guard<std::mutex> lock(queue_mutex_);
          return order_ids_by_logical_.at(logical_id);
      }

      using _imp_t::run;

   private:
      std::mutex queue_mutex_;
      queue<place_order_t> places_;
      queue<cancel_order_t> aborts_;
      bool auto_accept_;
      uint64_t id_;
      std::map<int32_t, uint64_t> order_ids_by_logical_;
      std::map<uint64_t, int64_t> cumulative_traded_;
      std::map<uint64_t, int64_t> cumulative_cancel_;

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
          std::lock_guard<std::mutex> lock(queue_mutex_);
          to.UserOrderLocalID = id_++;
          if (from.logical_id() > 0) order_ids_by_logical_[from.logical_id()] = to.UserOrderLocalID;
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
          return auto_accept_;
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
          ostringstream oss;
          oss<<result.local_id();
          result.set_exchange_id(oss.str());
          result.set_volume(order.VolumeTraded);
          result.set_cancel(order.cancel);
          result.set_price(order.price);
          result.set_filled_volume(order.filled_volume);
          result.set_cancel_volume(order.cancel_volume != 0 ? order.cancel_volume : order.cancel);
          result.set_avg_filled_px(order.price);
          result.set_status(order_result_t::status_t(order.Status));
          result.set_done(order.Done);
          return true;
      }
};

void td_exchange_t::send(msg_t& req, shared_ptr<receptor_i> recptor)
{
   return impl_->send(req, recptor);
}

uint64_t td_exchange_t::order_id(int32_t logical_id)
{
    return impl_->order_id(logical_id);
}

bool td_exchange_t::dequeue(place_order_t& place)
{
    return impl_->dequeue(place);
}

bool td_exchange_t::dequeue(cancel_order_t& abort)
{
    return impl_->dequeue(abort);
}

td_exchange_t::td_exchange_t(bool auto_accept):
   impl_(new exchange_imp_t(auto_accept))
{
   impl_->run();
}

td_exchange_t::~td_exchange_t()
{
}

void td_exchange_t::on_order(uint64_t id, int status, int64_t volume, int64_t cancel, double price, bool done)
{
    impl_->on_order(id, status, volume, cancel, price, done);
}

void td_exchange_t::on_order(uint64_t id, int status, int64_t filled_volume, bool done)
{
    impl_->on_order(id, status, filled_volume, done);
}

