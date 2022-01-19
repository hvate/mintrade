/* 2018 Ping Xu
 * All rights reserved.
 */

#include <ploutus/pricer/callback_market_t.h>
#include <ploutus/pricer/callback_trader_t.h>
#include <ploutus/i/sender_i.h>
#include <ploutus/i/receptor_i.h>
#include <ploutus/protobuf/db_t.h>
#include <protobuf/query_t.pb.h>
#include <memory>
#include <cassert>
#include "export.h"
#include "../ploutus/log/logger_t.h"


using namespace std;
using namespace ploutus::i;
using namespace ploutus::protobuf;
using namespace ploutus::pricer;

using ploutus::pricer::callback_trader_t;
using ploutus::pricer::callback_market_t;
using ploutus::log::logger_t;

extern "C"
{
    C_MOD_API void del_callback(void *callback)
    {
        delete static_cast<shared_ptr<ploutus::i::receptor_i> *>(callback);
    }
    
    C_MOD_API void * new_cb_trader(
        void * td,
        void (*callback)(uint32_t, const char *, size_t))
    {
        auto trader = *(static_cast<shared_ptr<sender_i> *>(td));
        auto cb = new shared_ptr<callback_trader_t>;
        (*cb).reset(new callback_trader_t(trader, callback));
        return cb;
    }
    C_MOD_API void del_cb_trader(void * cb)
    {
        auto prc = static_cast<shared_ptr<callback_trader_t> *>(cb);
        (*prc)->kill();
        delete prc;
    }
    C_MOD_API void cb_trader_place_order(
            void * cb,
            const char * contract,
            double price,
            int64_t volume,
            bool is_open,
            bool is_ioc,
            bool is_etf,
            int logical_id,
            int direction)
    {
        auto dir = place_order_t::NONE;
        if (direction == static_cast<int>(place_order_t::NONE))
        {
            dir = is_open ? place_order_t::OPEN : place_order_t::CLOSE_TODAY;
        }
        else
        {
            dir = static_cast<place_order_t::direction_t>(direction);
        }
        (*static_cast<shared_ptr<callback_trader_t> *>(cb))->
            place_order(contract, price, volume,
                        //is_open ? place_order_t::OPEN : place_order_t::CLOSE_TODAY,
                        dir,
                        is_ioc ? place_order_t::IOC : place_order_t::GFD,
                        is_etf ? place_order_t::ETF : place_order_t::NORMAL,
                        logical_id);
    }
    C_MOD_API void cb_trader_batch_place_order(
            void * cb,
            int n,
            const char * contract_list[],
            double* price_list,
            int64_t* volume_list,
            bool* is_open_list,
            bool* is_ioc_list,
            bool* is_etf_list,
            int32_t* logical_id_list)
    {
        place_order_t_direction_t direction_list[n];
        place_order_t_time_condition_t time_condition_list[n];
        place_order_t_operation_type_t type_list[n];
        for (int i = 0; i < n; ++i) {
            *(direction_list + i) = *(is_open_list + i) ? place_order_t::OPEN : place_order_t::CLOSE_TODAY;
            *(time_condition_list + i) = *(is_ioc_list + i) ? place_order_t::IOC : place_order_t::GFD;
            *(type_list + i) = *(is_etf_list + i) ? place_order_t::ETF : place_order_t::NORMAL;
        }
        (*static_cast<shared_ptr<callback_trader_t> *>(cb))->
            batch_place_order(n, contract_list, price_list, volume_list,
                        direction_list, time_condition_list, type_list, logical_id_list);
    }
    C_MOD_API void cb_trader_cancel_order(
        void * cb,
        uint64_t local_id)
    {
        (*static_cast<shared_ptr<callback_trader_t> *>(cb))->
            cancel_order(local_id);
    }
    C_MOD_API void cb_trader_cancel_order_external(
        void * cb,
        const char * exch_id)
    {
        (*static_cast<shared_ptr<callback_trader_t> *>(cb))->
            cancel_order(exch_id);
    }

    C_MOD_API void cb_trader_query_order(
        void * cb,
        const char * queryStr,
        const query_order_t::type_t kind)
    {
        (*static_cast<shared_ptr<callback_trader_t> *>(cb))->
            query_order(queryStr, kind);
    }

    C_MOD_API void * new_cb_market(
        void * md,
        void (*callback)(uint32_t, const char *, size_t))
    {
        auto market = *(static_cast<shared_ptr<sender_i> *>(md));
        auto cb = new shared_ptr<callback_market_t>;
        (*cb).reset(new callback_market_t(market, callback));
        return cb;
    }
    C_MOD_API void del_cb_market(void * cb)
    {
        auto prc = static_cast<shared_ptr<callback_market_t> *>(cb);
        (*prc)->kill();
        delete prc;
    }
    C_MOD_API void cb_market_subscribe(
        void * cb,
        const char * contract,
        int type)
    {
        logger_t::verbose("[cb_callback_market] subscribing contract = {}", contract);
        (*static_cast<shared_ptr<callback_market_t> *>(cb))->
            subscribe(contract, type);
    }
    C_MOD_API void cb_market_unsubscribe(void * cb)
    {
        (*static_cast<shared_ptr<callback_market_t> *>(cb))->
            unsubscribe();
    }
    
}
