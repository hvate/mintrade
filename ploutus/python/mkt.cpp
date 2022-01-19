/* 2014 Zhenyu Wu
 * All rights reserved.
 */

#ifndef __GNUC__
#include <lts_l2/md_exchange_t.h>
#include <lts/qd_exchange_t.h>
#include <lts/td_exchange_t.h>
#include <lts/md_exchange_t.h>
#endif
#include <amqp/md_exchange_t.h>
#include <amqp/md_server_t.h>
#include <zmq/md_exchange_t.h>
#include <zmq/md_server_t.h>
#include <xtp/td_exchange_t.h>
#include <xtp/md_exchange_t.h>
#include <rem/md_exchange_t.h>
#include <rem/td_exchange_t.h>
#include <ctp/md_exchange_t.h>
#include <ctp/td_exchange_t.h>
#include <dfitc/md_exchange_t.h>
#include <dfitc/l2md_exchange_t.h>
#include <dfitc/x1td_exchange_t.h>
#include <ustp/md_exchange_t.h>
#include <ustp/td_exchange_t.h>
#include <htjs/md_exchange_t.h>
#include <gva/md_exchange_t.h>
#include <ma/md_exchange_t.h>
#include <wind/td_exchange_t.h>
#include <wind_high/md_exchange_t.h>
#include <oes/md_exchange_t.h>
#include <sipui/md_exchange_t.h>
#include <remd/md_exchange_t.h>
#include <hxmd/md_exchange_t.h>
#include <gxmd/md_exchange_t.h>
#include <gxl2p/md_exchange_t.h>
#include <ustpl2/md_exchange_t.h>
#include <dcel2/md_exchange_t.h>
#include <oescap/md_exchange_t.h>
#include <ploutus/exchange/td_rander_t.h>

#include <ploutus/trade/trade_server_t.h>
#include <ploutus/signal/signal_server_t.h>
#include <memory>
#include <cassert>
#include "export.h"

using namespace std;
using namespace ploutus::i;
using namespace ploutus::exchange;

using ploutus::trade::trade_server_t;
using ploutus::signal::signal_server_t;

extern "C"
{
    C_MOD_API void * new_td_rander(
            unsigned int seed,
            double pass)
    {
        return new shared_ptr<ploutus::i::sender_i>(
                new td_rander_t(seed, pass));
    }

    C_MOD_API void * new_md(
        const char * ip,
        const char * broker,
        const char * user,
        const char * password,
        const char * location,
        const uint8_t type)
    {
        auto md = new shared_ptr<ploutus::i::sender_i>;

        switch (type)
        {
            case 30:
                (*md).reset(new ustpl2::md_exchange_t(ip, broker, user, password, location));
                break;
            case 29:
                (*md).reset(new oescap::md_exchange_t(ip, broker, user, password, location));
                break;
            case 28:
                (*md).reset(new dcel2::md_exchange_t(ip, broker, user, password, location));
                break;
            case 27:
                (*md).reset(new gxl2p::md_exchange_t(ip, broker, user, password, location));
                break;
            case 26:
                (*md).reset(new gxl2::md_exchange_t(ip, broker, user, password, location));
                break;
            case 25:
                (*md).reset(new hxmd::md_exchange_t(ip, broker, user, password, location));
                break;
            case 24:
                (*md).reset(new remd::md_exchange_t(ip, broker, user, password, location));
                break;
            case 23:
                (*md).reset(new sipui::md_exchange_t(ip, user, password));
                break;
            case 22:
                (*md).reset(new oes::md_exchange_t(ip, user, password));
                break;
            case 20:
                (*md).reset(new gva::md_exchange_t(ip, user));
                break;
            case 13:
                (*md).reset(new ma::md_exchange_t(
                            ip, broker, user, password, location));
                break;
            case 12:
                (*md).reset(new wind_high::md_exchange_t(
                            ip, user, password, location));
                break;
            case 10:
                (*md).reset(new xtp::md_exchange_t(
                            ip, broker, user, password, location));
                break;
            case 9:
                (*md).reset(new rem::md_exchange_t(
                            ip, broker, user, password, location));
                break;
            case 6:
                (*md).reset(new dfitc::l2md_exchange_t(
                            ip, broker, user, password));
                break;
            case 5:
                (*md).reset(new dfitc::md_exchange_t(
                            ip, broker, user, password));
                break;
            case 4:
                (*md).reset(new htjs::md_exchange_t(ip));
                break;
            case 3:
                (*md).reset(new ustp::md_exchange_t(
                            ip, broker, user, password));
                break;
            case 2:
#ifndef __GNUC__
                (*md).reset(new lts_l2::md_exchange_t(
                            ip, broker, user, password, location));
#else
                assert(false);
#endif
                break;
            case 1:
#ifndef __GNUC__
                (*md).reset(new lts::md_exchange_t(
                            ip, broker, user, password, location));
#else
                assert(false);
#endif
                break;
            case 0:
            default:
                (*md).reset(new ctp::md_exchange_t(
                            ip, broker, user, password));
                break;
        }
        return md;
    }

#ifndef __GNUC__
    C_MOD_API void * new_lts_qd(
        const char * ip,
        const char * broker,
        const char * user,
        const char * password,
        const char * product,
        const char * auth)
    {
        auto qd = new shared_ptr<lts::qd_exchange_t>;
        (*qd).reset(new lts::qd_exchange_t(
            ip, broker, user, password, product, auth));
        return qd;
    }
#endif
    C_MOD_API void * new_amq_md(
        const char * host,
        const int port,
        const char * user,
        const char * password)
    {
        return new shared_ptr<ploutus::i::sender_i>(
            new amqp::md_exchange_t(host, port, user, password));
    }
    C_MOD_API void * new_amq_svr(
        void * md,
        const char * host,
        const int port,
        const char * user,
        const char * password)
    {
        assert(md);
        auto market = *(static_cast<shared_ptr<sender_i> *>(md));
        return new shared_ptr<ploutus::i::sender_i>(
            new amqp::md_server_t(host, port, user, password, market));
    }

    C_MOD_API void * new_zmq_md(
        const char * pub_addr,
        const char * svr_addr)
    {
        return new shared_ptr<ploutus::i::sender_i>(
            new zmq::md_exchange_t(pub_addr, svr_addr));
    }
    C_MOD_API void * new_zmq_svr(
        void * md,
        const char * svr_addr,
        const char * pub_addr)
    {
        assert(md);
        auto market = *(static_cast<shared_ptr<sender_i> *>(md));
        return new shared_ptr<ploutus::i::sender_i>(
            new zmq::md_server_t(svr_addr, pub_addr, market));
    }

    C_MOD_API void * new_td(
        const char * ip,
        const char * broker,
        const char * user,
        const char * password,
        const char * product,
        const char * auth,
        const char * location,
        const char * investor,
        const char * appid,
        const char * authcode,
        const uint8_t type)
    {
        auto td = new shared_ptr<ploutus::i::sender_i>;

        switch (type)
        {
            case 6:
                (*td).reset(new dfitc::x1td_exchange_t(
                            ip, broker, user, password));
                break;
            case 11:
                (*td).reset(new wind::td_exchange_t(
                            ip, broker,user, password,location,investor));
                break;
            case 10:
                (*td).reset(new xtp::td_exchange_t(
                            ip, broker, user, password, location));
                break;
            case 9:
                (*td).reset(new rem::td_exchange_t(
                            ip, broker, user, password, location, investor, appid, authcode));
                break;
            case 3:
                (*td).reset(new ustp::td_exchange_t(
                            ip, broker, user, password, location, investor));
                break;
            case 1:
#ifndef __GNUC__
                (*td).reset(new lts::td_exchange_t(
                            ip, broker, user, password, product, auth, location));
#else
                assert(false);
#endif
                break;
            case 0:
            default:
                (*td).reset(new ctp::td_exchange_t(
                            ip, broker, user, password, appid, authcode));
                break;
        }
        return td;
    }

    C_MOD_API void * new_trade_server(void * td, bool allow_close_today)
    {
        assert(td);
        auto td_mkt = *(static_cast<shared_ptr<sender_i> *>(td));
        auto ts = new shared_ptr<trade_server_t>;
        *ts = trade_server_t::new_trade_server(td_mkt, allow_close_today);
        return ts;
    }
    C_MOD_API void trade_server_init_query(void * ts)
    {
        (*static_cast<shared_ptr<trade_server_t> *>(ts))->init_query();
    }
    C_MOD_API void trade_server_reload_config(void * ts)
    {
        (*static_cast<shared_ptr<trade_server_t> *>(ts))->reload_config();
    }
    C_MOD_API void trade_server_reload_position(void * ts)
    {
        (*static_cast<shared_ptr<trade_server_t> *>(ts))->reload_position();
    }
    C_MOD_API void trade_server_log_position(void * ts, const char * contract)
    {
        (*static_cast<shared_ptr<trade_server_t> *>(ts))->print_positions(contract);
    }
    C_MOD_API void trade_server_reset_margin(void * ts, long diff)
    {
        (*static_cast<shared_ptr<trade_server_t> *>(ts))->reset_margin(diff);
    }

    C_MOD_API void * new_signal_server(void * md, bool multithread)
    {
        assert(md);
        auto md_mkt = *(static_cast<shared_ptr<sender_i> *>(md));
        auto ss = new shared_ptr<signal_server_t>;
        *ss = signal_server_t::new_signal_server(md_mkt, multithread);
        return ss;
    }

    C_MOD_API void del_market(void *md)
    {
        delete static_cast<shared_ptr<ploutus::i::sender_i> *>(md);
    }
}
