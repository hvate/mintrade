/* 2018 Ping Xu
 * All rights reserved.
 */

#include <ploutus/pricer/strategy/order_handler_t.h>
#include <ploutus/pricer/strategy/losswin_handler_t.h>
#include <ploutus/i/sender_i.h>
#include <ploutus/i/receptor_i.h>
#include <memory>
#include <cassert>
#include "export.h"
#include <iostream>

using namespace std;
using namespace ploutus::i;
using namespace ploutus::protobuf;
using namespace ploutus::pricer::strategy;

using ploutus::pricer::strategy::order_handler_t;
using ploutus::pricer::strategy::losswin_handler_t;

extern "C"
{
    C_MOD_API void del_order_handler(void * handler)
    {
        delete static_cast<shared_ptr<ploutus::i::receptor_i> *>(handler);
    }
    C_MOD_API void * new_order_handler(
        const char * strategy,
        void * ts,
        void * ss)
    {
        auto trader = *(static_cast<shared_ptr<sender_i> *>(ts));
        auto signal_server = *(static_cast<shared_ptr<sender_i> *>(ss));
        auto order_handler = new shared_ptr<order_handler_t>;
        (*order_handler).reset(new order_handler_t(strategy, trader, signal_server));
        return order_handler;
    }
    C_MOD_API void order_handler_set_chain(void * handler, void * r)
    {
        auto receptor = *(static_cast<shared_ptr<receptor_i> *>(r));
        (*static_cast<shared_ptr<order_handler_t> *>(handler))->set_chain(receptor);
    }
    C_MOD_API void order_handler_subscribe(void * handler)
    {
        (*static_cast<shared_ptr<order_handler_t> *>(handler))->subscribe();
    }
    C_MOD_API void order_handler_unsubscribe(void * handler)
    {
        (*static_cast<shared_ptr<order_handler_t> *>(handler))->unsubscribe();
    }
    C_MOD_API void order_handler_place_order(
        void  * handler,
        uint64_t timestamp,
        int64_t volume,
        double price,
        int64_t time_cond)
    {
        (*static_cast<shared_ptr<order_handler_t> *>(handler))->place_limit_order(
            timestamp,
            volume,
            price,
            time_cond==1 ? place_order_t::IOC : place_order_t::GFD);
    }
    C_MOD_API void order_handler_cancel_order(
        void * handler,
        uint64_t local_id)
    {
        (*static_cast<shared_ptr<order_handler_t> *>(handler))->cancel_limit_order(local_id);
    }
    C_MOD_API double order_handler_get_realized_pnl(void * handler)
    {
        auto position = (*static_cast<shared_ptr<order_handler_t> *>(handler))->get_position();
        return position.realized_pnl;
    }
    C_MOD_API double order_handler_get_unrealized_pnl(void * handler)
    {
        auto position = (*static_cast<shared_ptr<order_handler_t> *>(handler))->get_position();
        return position.unrealized_pnl;
    }
    C_MOD_API int64_t order_handler_get_position(void * handler)
    {
        auto position = (*static_cast<shared_ptr<order_handler_t> *>(handler))->get_position();
        return position.current_position;
    }
    C_MOD_API int64_t order_handler_get_volume(void * handler)
    {
        auto position = (*static_cast<shared_ptr<order_handler_t> *>(handler))->get_position();
        return position.total_volume;
    }
    C_MOD_API double order_handler_get_commission(void * handler)
    {
        auto position = (*static_cast<shared_ptr<order_handler_t> *>(handler))->get_position();
        return position.total_commission;
    }
    
                                                    

    C_MOD_API void del_losswin_handler(void * handler)
    {
        delete static_cast<shared_ptr<ploutus::i::receptor_i> *>(handler);
    }
    C_MOD_API void * new_losswin_handler(
        const char * strategy,
        void * ts,
        void * ss)
    {
        auto trader = *(static_cast<shared_ptr<sender_i> *>(ts));
        auto signal_server = *(static_cast<shared_ptr<sender_i> *>(ss));
        auto order_handler = new shared_ptr<order_handler_t>;
        (*order_handler).reset(new order_handler_t(strategy, trader, signal_server));
        auto losswin_handler = new shared_ptr<losswin_handler_t>;
        (*losswin_handler).reset(new losswin_handler_t(*order_handler));
        (*order_handler)->set_chain(*losswin_handler, false);
        return losswin_handler;
    }
    C_MOD_API void losswin_handler_set_chain(void * handler, void * r)
    {
        auto receptor =*(static_cast<shared_ptr<receptor_i> *>(r));
        (*static_cast<shared_ptr<losswin_handler_t> *>(handler))->set_chain(receptor);
    }
    C_MOD_API void losswin_handler_subscribe(void * handler)
    {
        (*static_cast<shared_ptr<losswin_handler_t> *>(handler))->subscribe();
    }
    C_MOD_API void losswin_handler_unsubscribe(void * handler)
    {
        (*static_cast<shared_ptr<losswin_handler_t> *>(handler))->unsubscribe();
    }
    C_MOD_API uint64_t losswin_handler_place_losswin_order(
        void * handler,
        uint64_t timestamp,
        int64_t volume,
        double target_px,
        double profit_px,
        double loss_px)
    {
        uint64_t local_id = (*static_cast<shared_ptr<losswin_handler_t> *>(handler))->place_limit_order(
            timestamp,
            volume,
            target_px,
            profit_px,
            loss_px);
        return local_id;
    }
    C_MOD_API void losswin_handler_terminate(void * handler, uint64_t count)
    {
        (*static_cast<shared_ptr<losswin_handler_t> *>(handler))->terminate(count);
    }
    C_MOD_API double losswin_handler_get_realized_pnl(void * handler)
    {
        auto position = (*static_cast<shared_ptr<losswin_handler_t> *>(handler))->get_order_handler()->get_position();
        return position.realized_pnl;
    }
    C_MOD_API double losswin_handler_get_unrealized_pnl(void * handler)
    {
        auto position = (*static_cast<shared_ptr<losswin_handler_t> *>(handler))->get_order_handler()->get_position();
        return position.unrealized_pnl;
    }
    C_MOD_API int64_t losswin_handler_get_position(void * handler)
    {
        auto position = (*static_cast<shared_ptr<losswin_handler_t> *>(handler))->get_order_handler()->get_position();
        return position.current_position;
    }
    C_MOD_API int64_t losswin_handler_get_volume(void * handler)
    {
        auto position = (*static_cast<shared_ptr<losswin_handler_t> *>(handler))->get_order_handler()->get_position();
        return position.total_volume;
    }
    C_MOD_API double losswin_handler_get_commission(void * handler)
    {
        auto position = (*static_cast<shared_ptr<losswin_handler_t> *>(handler))->get_order_handler()->get_position();
        return position.total_commission;
    }
}
