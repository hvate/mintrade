/*
 * 2026 Hvate
 * All rights reserved.
 */

#ifdef PLOUTUS_BUILD_AMQP
#include <amqp/md_exchange_t.h>
#include <amqp/md_server_t.h>
#endif
#ifdef PLOUTUS_BUILD_ZMQ
#include <zmq/md_exchange_t.h>
#include <zmq/md_server_t.h>
#endif
#ifdef PLOUTUS_BUILD_XTP
#include <xtp/md_exchange_t.h>
#include <xtp/td_exchange_t.h>
#endif
#ifdef PLOUTUS_BUILD_REM
#include <rem/md_exchange_t.h>
#include <rem/td_exchange_t.h>
#endif
#ifdef PLOUTUS_BUILD_CTP
#include <ctp/md_exchange_t.h>
#include <ctp/td_exchange_t.h>
#endif
#ifdef PLOUTUS_BUILD_DFITC
#include <dfitc/md_exchange_t.h>
#include <dfitc/l2md_exchange_t.h>
#include <dfitc/x1td_exchange_t.h>
#endif
#ifdef PLOUTUS_BUILD_USTP
#include <ustp/md_exchange_t.h>
#include <ustp/td_exchange_t.h>
#endif
#ifdef PLOUTUS_BUILD_OES
#include <oes/md_exchange_t.h>
#endif
#ifdef PLOUTUS_BUILD_SIPUI
#include <sipui/md_exchange_t.h>
#endif
#ifdef PLOUTUS_BUILD_REMD
#include <remd/md_exchange_t.h>
#endif
#ifdef PLOUTUS_BUILD_GXMD
#include <gxmd/md_exchange_t.h>
#endif
#ifdef PLOUTUS_BUILD_GXL2P
#include <gxl2p/md_exchange_t.h>
#endif
#ifdef PLOUTUS_BUILD_USTPL2
#include <ustpl2/md_exchange_t.h>
#endif
#ifdef PLOUTUS_BUILD_DCEL2
#include <dcel2/md_exchange_t.h>
#endif
#ifdef PLOUTUS_BUILD_OESCAP
#include <oescap/md_exchange_t.h>
#endif

#include "export.h"
#include "ploutus/log/logger_t.h"
#include "ploutus/exchange/td_rander_t.h"
#include "ploutus/trade/trade_server_t.h"
#include "ploutus/signal/signal_server_t.h"

using namespace ploutus::i;
using namespace ploutus::exchange;

using ploutus::trade::trade_server_t;
using ploutus::signal::signal_server_t;

namespace 
{
    void * fail_md(std::shared_ptr<ploutus::i::sender_i> * md, const char * msg, unsigned type)
    {
        PLOUTUS_LOGE("{} (type={})", msg, type);
        delete md;
        return nullptr;
    }

    void * fail_td(std::shared_ptr<ploutus::i::sender_i> * td, const char * msg, unsigned type)
    {
        PLOUTUS_LOGE("{} (type={})", msg, type);
        delete td;
        return nullptr;
    }

}  // namespace

extern "C"
{
    C_MOD_API void* new_td_rander(unsigned int seed, double pass)
    {
        return new std::shared_ptr<ploutus::i::sender_i>(new td_rander_t(seed, pass));
    }

    C_MOD_API void* new_md(const char* ip, const char* broker, const char* user, const char* password, const char* location, const uint8_t type)
    {
        auto md = new std::shared_ptr<ploutus::i::sender_i>;
        switch (type)
        {
#ifdef PLOUTUS_BUILD_USTPL2
            case 30:
                (*md).reset(new ustpl2::md_exchange_t(ip, broker, user, password, location));
                break;
#endif

#ifdef PLOUTUS_BUILD_OESCAP
            case 29:
                (*md).reset(new oescap::md_exchange_t(ip, broker, user, password, location));
                break;
#endif

#ifdef PLOUTUS_BUILD_DCEL2
            case 28:
                (*md).reset(new dcel2::md_exchange_t(ip, broker, user, password, location));
                break;
#endif

#ifdef PLOUTUS_BUILD_GXL2P
            case 27:
                (*md).reset(new gxl2p::md_exchange_t(ip, broker, user, password, location));
                break;
#endif

#ifdef PLOUTUS_BUILD_GXMD
            case 26:
                (*md).reset(new gxl2::md_exchange_t(ip, broker, user, password, location));
                break;
#endif

            case 25:
            case 20:
            case 4:
                return fail_md(md, "HTJS/GVA/HXMD adapters removed", type);

#ifdef PLOUTUS_BUILD_REMD
            case 24:
                (*md).reset(new remd::md_exchange_t(ip, broker, user, password, location));
                break;
#endif

#ifdef PLOUTUS_BUILD_SIPUI
            case 23:
                (*md).reset(new sipui::md_exchange_t(ip, user, password));
                break;
#endif

#ifdef PLOUTUS_BUILD_OES
            case 22:
                (*md).reset(new oes::md_exchange_t(ip, user, password));
                break;
#endif

            case 13:
                return fail_md(md, "MA adapter removed", type);

#ifdef PLOUTUS_BUILD_XTP
            case 10:
                (*md).reset(new xtp::md_exchange_t(ip, broker, user, password, location));
                break;
#endif

#ifdef PLOUTUS_BUILD_REM
            case 9:
                (*md).reset(new rem::md_exchange_t(ip, broker, user, password, location));
                break;
#endif

#ifdef PLOUTUS_BUILD_DFITC
            case 6:
                (*md).reset(new dfitc::l2md_exchange_t(ip, broker, user, password));
                break;

            case 5:
                (*md).reset(new dfitc::md_exchange_t(ip, broker, user, password));
                break;
#endif

#ifdef PLOUTUS_BUILD_USTP
            case 3:
                (*md).reset(new ustp::md_exchange_t(ip, broker, user, password));
                break;
#endif

            case 2:
            case 1:
                return fail_md(md, "LTS/LTS_L2 adapters removed", type);

#ifdef PLOUTUS_BUILD_CTP
            case 0:
                (*md).reset(new ctp::md_exchange_t(ip, broker, user, password));
                break;
#endif

            default:
                return fail_md(md, "MD adapter not built or unknown type", type);
        }
        return md;
    }

#ifdef PLOUTUS_BUILD_AMQP
    C_MOD_API void * new_amq_md(const char * host, const int port, const char * user, const char * password)
    {
        return new std::shared_ptr<ploutus::i::sender_i>(new amqp::md_exchange_t(host, port, user, password));
    }

    C_MOD_API void * new_amq_svr(void * md, const char * host, const int port, const char * user, const char * password)
    {
        if (!md)
        {
            PLOUTUS_LOGE("new_amq_svr: market handle is null");
            return nullptr;
        }
        auto market = *(static_cast<std::shared_ptr<sender_i> *>(md));
        return new std::shared_ptr<ploutus::i::sender_i>(new amqp::md_server_t(host, port, user, password, market));
    }
#endif

#ifdef PLOUTUS_BUILD_ZMQ
    C_MOD_API void * new_zmq_md(const char * pub_addr, const char * svr_addr)
    {
        return new std::shared_ptr<ploutus::i::sender_i>(new zmq::md_exchange_t(pub_addr, svr_addr));
    }

    C_MOD_API void * new_zmq_svr(void * md, const char * svr_addr, const char * pub_addr)
    {
        if (!md)
        {
            PLOUTUS_LOGE("new_zmq_svr: market handle is null");
            return nullptr;
        }
        auto market = *(static_cast<std::shared_ptr<sender_i> *>(md));
        return new std::shared_ptr<ploutus::i::sender_i>(new zmq::md_server_t(svr_addr, pub_addr, market));
    }
#endif

    C_MOD_API void * new_td(const char * ip, const char * broker, const char * user, const char * password, const char * product, const char * auth, const char * location, const char * investor, const char * appid, const char * authcode, const uint8_t type)
    {
        auto td = new std::shared_ptr<ploutus::i::sender_i>;
        switch (type)
        {
#ifdef PLOUTUS_BUILD_DFITC
            case 6:
                (*td).reset(new dfitc::x1td_exchange_t(ip, broker, user, password));
                break;
#endif

#ifdef PLOUTUS_BUILD_XTP
            case 10:
                (*td).reset(new xtp::td_exchange_t(ip, broker, user, password, location));
                break;
#endif

#ifdef PLOUTUS_BUILD_REM
            case 9:
                (*td).reset(new rem::td_exchange_t(ip, broker, user, password, location, investor, appid, authcode));
                break;
#endif

#ifdef PLOUTUS_BUILD_USTP
            case 3:
                (*td).reset(new ustp::td_exchange_t(ip, broker, user, password, location, investor));
                break;
#endif

            case 1:
                return fail_td(td, "LTS adapter removed", type);

#ifdef PLOUTUS_BUILD_CTP
            case 0:
                (*td).reset(new ctp::td_exchange_t(ip, broker, user, password, appid, authcode));
                break;
#endif

            default:
                return fail_td(td, "TD adapter not built or unknown type", type);
        }
        return td;
    }

    C_MOD_API void * new_trade_server(void * td, bool allow_close_today)
    {
        assert(td);
        auto td_mkt = *(static_cast<std::shared_ptr<sender_i> *>(td));
        auto ts = new std::shared_ptr<trade_server_t>;
        *ts = trade_server_t::new_trade_server(td_mkt, allow_close_today);
        return ts;
    }

    C_MOD_API void trade_server_init_query(void * ts)
    {
        (*static_cast<std::shared_ptr<trade_server_t> *>(ts))->init_query();
    }

    C_MOD_API void trade_server_reload_config(void * ts)
    {
        (*static_cast<std::shared_ptr<trade_server_t> *>(ts))->reload_config();
    }

    C_MOD_API void trade_server_reload_position(void * ts)
    {
        (*static_cast<std::shared_ptr<trade_server_t> *>(ts))->reload_position();
    }

    C_MOD_API void trade_server_log_position(void * ts, const char * contract)
    {
        (*static_cast<std::shared_ptr<trade_server_t> *>(ts))->print_positions(contract);
    }

    C_MOD_API void trade_server_reset_margin(void * ts, long diff)
    {
        (*static_cast<std::shared_ptr<trade_server_t> *>(ts))->reset_margin(diff);
    }

    C_MOD_API void * new_signal_server(void * md, bool multithread)
    {
        assert(md);
        auto md_mkt = *(static_cast<std::shared_ptr<sender_i> *>(md));
        auto ss = new std::shared_ptr<signal_server_t>;
        *ss = signal_server_t::new_signal_server(md_mkt, multithread);
        return ss;
    }

    C_MOD_API void del_market(void *md)
    {
        delete static_cast<std::shared_ptr<ploutus::i::sender_i> *>(md);
    }
}
