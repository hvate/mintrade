/* 2014 Zhenyu Wu
 * All rights reserved.
 */

#include <ploutus/pricer/tick_dumper_t.h>
#include <ploutus/pricer/query_dumper_t.h>
#include <ploutus/pricer/cond_trader_t.h>
#include <ploutus/pricer/callback_pricer_t.h>
#include <ploutus/pricer/strategy/regression_t.h>
#include <ploutus/pricer/strategy/test_place_order_t.h>
#include <ploutus/pricer/strategy/delay_test_t.h>
#include <ploutus/pricer/strategy/signal_dumper_t.h>
#include <ploutus/pricer/strategy/model_dumper_t.h>
#include <ploutus/exchange/td_console_t.h>
#include <ploutus/signal/signal_server_t.h>
#include <ploutus/i/sender_i.h>
#include <ploutus/i/receptor_i.h>
#include <ploutus/protobuf/db_t.h>
#include <protobuf/query_t.pb.h>
#include <memory>
#include <cassert>
#include "export.h"


using namespace std;
using namespace ploutus::i;
using namespace ploutus::protobuf;
using namespace ploutus::pricer;

using ploutus::signal::signal_server_t;
using ploutus::exchange::td_console_t;

using ploutus::pricer::strategy::regression_t;
using ploutus::pricer::strategy::test_place_order_t;
using ploutus::pricer::strategy::delay_test_t;
using ploutus::pricer::strategy::signal_dumper_t;
using ploutus::pricer::strategy::model_dumper_t;
using ploutus::protobuf::query_order_t;

extern "C"
{
    C_MOD_API void del_pricer(void *pricer)
    {
        delete static_cast<shared_ptr<ploutus::i::receptor_i> *>(pricer);
    }
    C_MOD_API void * new_cb_pricer(
            void * md,
            void * td,
            void (*callback)(uint32_t, const char *, size_t))
    {
        auto market = *(static_cast<shared_ptr<sender_i> *>(md));
        auto trader = *(static_cast<shared_ptr<sender_i> *>(td));
        auto cb = new shared_ptr<callback_pricer_t>;
        (*cb).reset(new callback_pricer_t(market, trader, callback));
        return cb;
    }
    C_MOD_API void del_cb_pricer(void * cb)
    {
        auto prc = static_cast<shared_ptr<callback_pricer_t> *>(cb);
        (*prc)->kill();
        delete prc;
    }
    C_MOD_API void cb_place_order(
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
        (*static_cast<shared_ptr<callback_pricer_t> *>(cb))->
            place_order(contract, price, volume,
                        //is_open ? place_order_t::OPEN : place_order_t::CLOSE_TODAY,
                        dir,
                        is_ioc ? place_order_t::IOC : place_order_t::GFD,
                        is_etf ? place_order_t::ETF : place_order_t::NORMAL,
                        logical_id);
    }
    C_MOD_API void cb_batch_place_order(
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
        (*static_cast<shared_ptr<callback_pricer_t> *>(cb))->
            batch_place_order(n, contract_list, price_list, volume_list,
                        direction_list, time_condition_list, type_list, logical_id_list);
    }


    C_MOD_API void cb_cancel_order(
        void * cb,
        uint64_t local_id,
        const char * exchange_id)
    {
        (*static_cast<shared_ptr<callback_pricer_t> *>(cb))->
            cancel_order(local_id, exchange_id);
    }
    C_MOD_API void cb_subscribe(
            void * cb,
            const char * contract,
            int type)
    {
        (*static_cast<shared_ptr<callback_pricer_t> *>(cb))->
            subscribe(contract, type);
    }
    C_MOD_API void cb_unsubscribe(void * cb)
    {
        (*static_cast<shared_ptr<callback_pricer_t> *>(cb))->
            unsubscribe();
    }
    C_MOD_API void cb_money_transfer(
            void * cb,
            const char * currency_kind,
            const char * account,
            const double amount,
            const bool is_trans_in)
    {
        (*static_cast<shared_ptr<callback_pricer_t> *>(cb))->
            money_transfer(currency_kind, account, amount, is_trans_in);
    }

    C_MOD_API void cb_query_order(
        void * cb,
        const char * queryStr,
        const query_order_t::type_t kind)
    {
        (*static_cast<shared_ptr<callback_pricer_t> *>(cb))->
            query_order(queryStr, kind);
    }
    C_MOD_API void * new_tick_dumper(void * md, void * db, const char * instr, int level)
    {
        assert(md && db && instr);
        auto market = *(static_cast<shared_ptr<sender_i> *>(md));
        auto database = *(static_cast<shared_ptr<db_t> *>(db));
        auto dumper = new shared_ptr<ploutus::i::receptor_i>;
        *dumper = tick_dumper_t::new_tick_dumper(market, database, instr, level);
        return dumper;
    }
    C_MOD_API void * new_query_dumper(void * td, void * db, const char * filename)
    {
        assert(td && db);
        auto market = *(static_cast<shared_ptr<sender_i> *>(td));
        auto database = *(static_cast<shared_ptr<db_t> *>(db));
        auto dumper = new shared_ptr<ploutus::i::receptor_i>;
        *dumper = query_dumper_t::new_query_dumper(market, database, filename);
        return dumper;
    }
    C_MOD_API void query_dumper_query(void * dumper, query_order_t::type_t kind, const char *instr)
    {
        assert(dumper);
        (*static_cast<shared_ptr<query_dumper_t> *>(dumper))->
            query_action(kind, instr);
    }
    C_MOD_API void * new_cond_trader(
            void * md,
            void * td,
            const char * instr,
            const char * price_cond,
            uint64_t volume,
            const char * trade_price,
            const char * mode)
    {
        assert(md && td);
        auto md_mkt = *(static_cast<shared_ptr<sender_i> *>(md));
        auto td_mkt = *(static_cast<shared_ptr<sender_i> *>(td));
        auto trader = new shared_ptr<ploutus::i::receptor_i>;
        *trader = cond_trader_t::new_cond_trader(
                md_mkt,
                td_mkt,
                instr,
                price_cond,
                volume,
                trade_price,
                mode);
        return trader;
    }
    C_MOD_API void * new_td_console(void * td)
    {
        assert(td);
        auto td_mkt = *(static_cast<shared_ptr<sender_i> *>(td));
        auto td_con = new shared_ptr<receptor_i>;
        *td_con = td_console_t::new_console(td_mkt);
        return td_con;
    }
    C_MOD_API void * new_td_console_md(void * ss, void * td)
    {
        assert(td);
        assert(ss);
        auto ss_mkt = *(static_cast<shared_ptr<signal_server_t> *>(ss));
        auto td_mkt = *(static_cast<shared_ptr<sender_i> *>(td));
        auto td_con = new shared_ptr<receptor_i>;
        *td_con = td_console_t::new_console(ss_mkt,td_mkt);
        return td_con;
    }

    C_MOD_API void td_console_place_limit_order(
            void * con,
            const char * instr,
            double price,
            uint64_t volume,
            int32_t time_condition)
    {
        assert(con);
        auto td_con 
            = dynamic_pointer_cast<td_console_t>(
                    *(static_cast<shared_ptr<receptor_i> *>(con)));
        td_con->place_limit_order(
                instr, price, volume, time_condition);
    }

    C_MOD_API void td_console_flat_order(
            void * con)
    {
        assert(con);
        auto td_con 
            = dynamic_pointer_cast<td_console_t>(
                    *(static_cast<shared_ptr<receptor_i> *>(con)));
        td_con->placeFlatOrder();
    }

    C_MOD_API void td_console_change_position(
            void * con,
            const char * instr1,
            int64_t volume1,
            const char * instr2,
            int64_t volume2)
    {
        assert(con);
        auto td_con 
            = dynamic_pointer_cast<td_console_t>(
                    *(static_cast<shared_ptr<receptor_i> *>(con)));
        td_con->change_position(instr1, volume1, instr2, volume2);
    }


    C_MOD_API void td_console_place_losswin_order(
            void * con,
            const char * instr,
            int64_t volume,
            double target_price, 
            double profit_px,
            double loss_px,
            double filledPrice,
            int type)
    {
        assert(con);
        auto td_con 
            = dynamic_pointer_cast<td_console_t>(
                    *(static_cast<shared_ptr<receptor_i> *>(con)));
        switch(type)
        {
        case 1:
            td_con->place_losswin_limit_order(
                instr, volume, target_price, profit_px, loss_px);
            break;
        case 2:
            td_con->place_losswin_market_order(
                instr, volume, profit_px, loss_px);
            break;
        case 3:
            td_con->place_losswin_win_order(
                instr, volume, filledPrice, profit_px, loss_px);
            break;
        case 4:
            td_con->place_losswin_loss_order(
                instr, volume, filledPrice, loss_px);
            break;
        }
        
    }

    C_MOD_API void td_console_aggressive_limit_order(
            void * con,
            const char * instr,
            uint64_t volume)
    {
        assert(con);
        auto td_con 
            = dynamic_pointer_cast<td_console_t>(
                    *(static_cast<shared_ptr<receptor_i> *>(con)));
        td_con->aggressive_limit_order(
                instr, volume);
    }

    C_MOD_API void td_console_smart_market_order(
            void * con,
            const char * instr,
            uint64_t volume)
    {
        assert(con);
        auto td_con 
            = dynamic_pointer_cast<td_console_t>(
                    *(static_cast<shared_ptr<receptor_i> *>(con)));
        td_con->smart_market_order(
                instr, volume);
    }

    C_MOD_API void td_console_smart_limit_order(
            void * con,
            const char * instr,
            uint64_t volume)
    {
        assert(con);
        auto td_con 
            = dynamic_pointer_cast<td_console_t>(
                    *(static_cast<shared_ptr<receptor_i> *>(con)));
        td_con->smart_limit_order(
                instr, volume);
    }

    C_MOD_API void td_console_gfd_limit_order(
            void * con,
            const char * instr,
            uint64_t volume,
            double price)
    {
        assert(con);
        auto td_con 
            = dynamic_pointer_cast<td_console_t>(
                    *(static_cast<shared_ptr<receptor_i> *>(con)));
        td_con->gfd_limit_order(
                instr, volume, price);
    }


    C_MOD_API void td_console_add_contract(
        void *con,
        const char * contract,
        const char * tag,
        int kind)
    {
        assert(con);
        auto td_con 
            = dynamic_pointer_cast<td_console_t>(
                    *(static_cast<shared_ptr<receptor_i> *>(con)));
        td_con->add_contract(contract, tag, kind);
    }
    C_MOD_API void td_test_place_order(
            void * con,
            const char * instr,
            double price,
            uint64_t volume,
            int32_t time_condition,
            int32_t direction,
            int thread_num,
            int oper)
    {
        assert(con);
        auto td_con 
            = dynamic_pointer_cast<td_console_t>(
                    *(static_cast<shared_ptr<receptor_i> *>(con)));
        td_con->multithread_place_order(
                instr, price, volume, time_condition, direction, thread_num, oper);
    }
    C_MOD_API void td_console_place_order(
            void * con,
            const char * instr,
            double price,
            int64_t volume,
            int32_t time_condition,
            int32_t direction,
            int oper)
    {
        assert(con);
        auto td_con 
            = dynamic_pointer_cast<td_console_t>(
                    *(static_cast<shared_ptr<receptor_i> *>(con)));
        td_con->place_order(
                instr, price, volume, time_condition, direction, oper);
    }
    C_MOD_API void td_console_query_order(
        void * con,
        const char * queryStr,
        const query_order_t::type_t kind)
    {
        assert(con);
        auto td_con
            = dynamic_pointer_cast<td_console_t>(
                *(static_cast<shared_ptr<receptor_i> *>(con)));
                td_con->query_order(queryStr, kind);
    }
    C_MOD_API void * new_signal_dumper(
        void * ss,
        const char * stime,
        const char * etime,
        const char * filename)
    {
        auto s_server = *(static_cast<shared_ptr<sender_i> *>(ss));
        auto dumper = new shared_ptr<receptor_i>;
        *dumper = signal_dumper_t::new_signal_dumper(s_server, stime, etime, filename);
        auto d = dynamic_pointer_cast<signal_dumper_t>(
            *(static_cast<shared_ptr<receptor_i> *>(dumper)));
        d->run();
        return dumper;
    }
    C_MOD_API void * new_model_dumper(
        void * ss,
        const char * filename)
    {
        auto s_server = *(static_cast<shared_ptr<sender_i> *>(ss));
        auto dumper = new shared_ptr<receptor_i>;
        *dumper = model_dumper_t::new_model_dumper(s_server, filename);
        auto d = dynamic_pointer_cast<model_dumper_t>(
            *(static_cast<shared_ptr<receptor_i> *>(dumper)));
        d->run();
        return dumper;
    }
    
    C_MOD_API void print_dumper_stat(void * dumper)
    {
       auto d = dynamic_pointer_cast<signal_dumper_t>(
            *(static_cast<shared_ptr<receptor_i> *>(dumper)));
        d->print_stat();
    }
    C_MOD_API void * new_delay_tester(
        void * ts,
        void * ss,
        const char * symbol,
        int delay,
        int interval,
        int total_ticks,
        int order_per_tick)
    {
        assert(ts);
        auto t_server = *(static_cast<shared_ptr<sender_i> *>(ts));
        auto s_server = *(static_cast<shared_ptr<sender_i> *>(ss));
        auto strat = new shared_ptr<receptor_i>;
        *strat = delay_test_t::new_delay_tester(
            t_server, s_server, symbol, delay, interval, total_ticks, order_per_tick);

        auto tester = dynamic_pointer_cast<delay_test_t>(
            *(static_cast<shared_ptr<receptor_i> *>(strat)));
        tester->subscribe_symbol(symbol);
        return strat;
    }
    C_MOD_API void * new_test_place_order(void * ts,
                                          void * ss,
                                          const char * strategy_name)
    {
        assert(ts);
        auto t_server = *(static_cast<shared_ptr<sender_i> *>(ts));
        auto s_server = *(static_cast<shared_ptr<sender_i> *>(ss));
        auto strat = new shared_ptr<receptor_i>;
        *strat = test_place_order_t::new_test_place_order(t_server, s_server);

        auto strategy = dynamic_pointer_cast<test_place_order_t>(
            *(static_cast<shared_ptr<receptor_i> *>(strat)));
        strategy->init(strategy_name);
        return strat;
    }
    C_MOD_API void * new_strategy(
            const char * strategy_name,
            const char * tradingday,
            void * ts,
            void * ss)
    {
        assert(ts);
        auto t_server = *(static_cast<shared_ptr<sender_i> *>(ts));
        auto s_server = *(static_cast<shared_ptr<sender_i> *>(ss));
        auto strat = new shared_ptr<receptor_i>;
        *strat = regression_t::new_strategy(strategy_name, tradingday, t_server, s_server);
        return strat;
    }

    C_MOD_API void start_strategy(void * strat)
    {
        assert(strat);
        auto strategy
            = dynamic_pointer_cast<regression_t>(
                    *(static_cast<shared_ptr<receptor_i> *>(strat)));
        strategy->start();
    }
    C_MOD_API void freeze_strategy(void * strat)
    {
        assert(strat);
        auto strategy
            = dynamic_pointer_cast<regression_t>(
                    *(static_cast<shared_ptr<receptor_i> *>(strat)));
        strategy->freeze();
    }
    C_MOD_API void unfreeze_strategy(void * strat)
    {
        assert(strat);
        auto strategy
            = dynamic_pointer_cast<regression_t>(
                    *(static_cast<shared_ptr<receptor_i> *>(strat)));
        strategy->unfreeze();
    }
    C_MOD_API void stop_strategy(void * strat)
    {
        assert(strat);
        auto strategy
            = dynamic_pointer_cast<regression_t>(
                    *(static_cast<shared_ptr<receptor_i> *>(strat)));
        strategy->stop();
    }
    C_MOD_API void show_strategy_status(void * strat)
    {
        assert(strat);
        auto strategy
            = dynamic_pointer_cast<regression_t>(
                    *(static_cast<shared_ptr<receptor_i> *>(strat)));
        strategy->show_status();
    }
    C_MOD_API void show_strategy_position(void * strat)
    {
        assert(strat);
        auto strategy
            = dynamic_pointer_cast<regression_t>(
                    *(static_cast<shared_ptr<receptor_i> *>(strat)));
        strategy->show_position();
    }
    C_MOD_API void show_strategy_pnl(void * strat)
    {
        assert(strat);
        auto strategy
            = dynamic_pointer_cast<regression_t>(
                    *(static_cast<shared_ptr<receptor_i> *>(strat)));
        strategy->show_pnl();
    }
    C_MOD_API void show_strategy_param(void * strat)
    {
        assert(strat);
        auto strategy
            = dynamic_pointer_cast<regression_t>(
                    *(static_cast<shared_ptr<receptor_i> *>(strat)));
        strategy->show_param();
    }
    C_MOD_API void set_strategy_max_loss(void * strat, double max_loss)
    {
        assert(strat);
        auto strategy
            = dynamic_pointer_cast<regression_t>(
                    *(static_cast<shared_ptr<receptor_i> *>(strat)));
        strategy->set_max_loss(max_loss);
    }
    C_MOD_API void set_strategy_trade_size(void * strat, int trade_size)
    {
        assert(strat);
        auto strategy
            = dynamic_pointer_cast<regression_t>(
                    *(static_cast<shared_ptr<receptor_i> *>(strat)));
        strategy->set_trade_size(trade_size);
    }
    C_MOD_API void td_console_cancel_order(void * con, uint64_t id, const char * sysid)
    {
        assert(con);
        auto td_con 
            = dynamic_pointer_cast<td_console_t>(
                    *(static_cast<shared_ptr<receptor_i> *>(con)));
        td_con->cancel_order(id, sysid);
    }

}
