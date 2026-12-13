/*
 * 2026 Hvate
 * All rights reserved.
 *
 * mkt.cpp — Md / Td / Ts / Ss / 多路行情合并 工厂、Ts 配置与运行时 engine C ABI。
 * Ts 编排 rule_chain_t + order_ledger_t + order_router_t，外部并发安全。
 * Md / Td / Ts / Ss / 合并器句柄统一是 std::shared_ptr<sender_i>*，由 del_market 释放；
 * engine 句柄是 engine_t*，由 del_engine 释放（析构时没关停过就先关停）。
 */
#ifdef PLOUTUS_BUILD_AMQP
#include <amqp/md_exchange_t.h>
#include <amqp/md_server_t.h>
#endif
#ifdef PLOUTUS_BUILD_ZMQ
#include <zmq/md_exchange_t.h>
#include <zmq/md_server_t.h>
#endif
#ifdef PLOUTUS_BUILD_CTP
#include <ctp/md_exchange_t.h>
#include <ctp/td_exchange_t.h>
#endif
#ifdef PLOUTUS_BUILD_USTP
#include <ustp/md_exchange_t.h>
#include <ustp/td_exchange_t.h>
#endif
#ifdef PLOUTUS_BUILD_REM
#include <rem/md_exchange_t.h>
#include <rem/td_exchange_t.h>
#endif
#ifdef PLOUTUS_BUILD_XTP
#include <xtp/md_exchange_t.h>
#include <xtp/td_exchange_t.h>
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
#ifdef PLOUTUS_BUILD_DCEL2
#include <dcel2/md_exchange_t.h>
#endif
#ifdef PLOUTUS_BUILD_OESCAP
#include <oescap/md_exchange_t.h>
#endif
#ifdef PLOUTUS_BUILD_USTPL2
#include <ustpl2/md_exchange_t.h>
#endif

#include "export.h"
#include "ploutus/json/json.h"
#include "ploutus/log/logger_t.h"
#include "ploutus/exchange/md_merger_t.h"
#include "ploutus/backtest/exchange/td_rander_t.h"
#include "ploutus/trade/trade_server_t.h"
#include "ploutus/signal/signal_server_t.h"
#include "ploutus/runtime/engine_t.h"

using namespace ploutus::i;
using namespace ploutus::exchange;

using ploutus::runtime::engine_t;
using ploutus::trade::trade_server_t;
using ploutus::signal::signal_server_t;

namespace 
{
    trade_server_t& trade_server_from_handle(void* handle)
    {
        return static_cast<trade_server_t&>(**static_cast<std::shared_ptr<sender_i>*>(handle));
    }

    void* fail_md(std::shared_ptr<ploutus::i::sender_i>* md, const char* msg, unsigned type)
    {
        PLOUTUS_LOGE("[py_mkt] {} (type={})", msg, type);
        delete md;
        return nullptr;
    }

    void* fail_td(std::shared_ptr<ploutus::i::sender_i>* td, const char* msg, unsigned type)
    {
        PLOUTUS_LOGE("[py_mkt] {} (type={})", msg, type);
        delete td;
        return nullptr;
    }

    // Python 侧 Engine.STRATEGY..TD 与 engine_t::role_t 的声明顺序一致
    bool engine_role_from_int(int value, engine_t::role_t& role)
    {
        switch (value)
        {
            case 0: role = engine_t::role_t::strategy; return true;
            case 1: role = engine_t::role_t::md; return true;
            case 2: role = engine_t::role_t::signal; return true;
            case 3: role = engine_t::role_t::trade; return true;
            case 4: role = engine_t::role_t::td; return true;
            default: return false;
        }
    }

    template <typename T>
    bool engine_add_handle(void* engine, int role_value, void* handle, const char* name)
    {
        engine_t::role_t role;
        if (!engine || !handle || !engine_role_from_int(role_value, role))
        {
            PLOUTUS_LOGE("[py_mkt] engine add rejected role={} handle_null={} engine_null={}",
                role_value, handle == nullptr, engine == nullptr);
            return false;
        }

        try
        {
            static_cast<engine_t*>(engine)->add(role, *static_cast<std::shared_ptr<T>*>(handle), name ? name : "");
            return true;
        }
        catch (const std::exception& error)
        {
            PLOUTUS_LOGE("[py_mkt] engine add failed role={} name={} error={}",
                engine_t::role_name(role), name ? name : "", error.what());
            return false;
        }
    }

}  // namespace

extern "C"
{
    /** 随机模拟柜台：每单抽一次，先按 reject 拒单，再按 pass 决定成交或撤单（见 td_rander_t）。 */
    C_MOD_API void* new_td_rander(unsigned int seed, double pass, double reject)
    {
        return new std::shared_ptr<ploutus::i::sender_i>(new td_rander_t(seed, pass, reject));
    }

    C_MOD_API void* new_md(const char* ip, const char* broker, const char* user, const char* password, const char* location, const uint8_t type)
    {
        auto md = new std::shared_ptr<ploutus::i::sender_i>;
        switch (type)
        {
#ifdef PLOUTUS_BUILD_CTP
            case 0:
                (*md).reset(new ctp::md_exchange_t(ip, broker, user, password));
                break;
#endif

#ifdef PLOUTUS_BUILD_USTP
            case 1:
                (*md).reset(new ustp::md_exchange_t(ip, broker, user, password));
                break;
#endif

#ifdef PLOUTUS_BUILD_REM
            case 4:
                (*md).reset(new rem::md_exchange_t(ip, broker, user, password, location));
                break;
#endif

#ifdef PLOUTUS_BUILD_XTP
            case 5:
                (*md).reset(new xtp::md_exchange_t(ip, broker, user, password, location));
                break;
#endif

#ifdef PLOUTUS_BUILD_OES
            case 6:
                (*md).reset(new oes::md_exchange_t(ip, user, password));
                break;
#endif

#ifdef PLOUTUS_BUILD_SIPUI
            case 7:
                (*md).reset(new sipui::md_exchange_t(ip, user, password));
                break;
#endif

#ifdef PLOUTUS_BUILD_REMD
            case 8:
                (*md).reset(new remd::md_exchange_t(ip, broker, user, password, location));
                break;
#endif

#ifdef PLOUTUS_BUILD_GXMD
            case 9:
                (*md).reset(new gxl2::md_exchange_t(ip, broker, user, password, location));
                break;
#endif

#ifdef PLOUTUS_BUILD_GXL2P
            case 10:
                (*md).reset(new gxl2p::md_exchange_t(ip, broker, user, password, location));
                break;
#endif

#ifdef PLOUTUS_BUILD_DCEL2
            case 11:
                (*md).reset(new dcel2::md_exchange_t(ip, broker, user, password, location));
                break;
#endif

#ifdef PLOUTUS_BUILD_OESCAP
            case 12:
                (*md).reset(new oescap::md_exchange_t(ip, broker, user, password, location));
                break;
#endif

#ifdef PLOUTUS_BUILD_USTPL2
            case 13:
                (*md).reset(new ustpl2::md_exchange_t(ip, broker, user, password, location));
                break;
#endif

            default:
                return fail_md(md, "MD adapter not built or unknown type", type);
        }
        return md;
    }

#ifdef PLOUTUS_BUILD_AMQP
    C_MOD_API void * new_amq_md(const char* host, const int port, const char* user, const char* password)
    {
        return new std::shared_ptr<ploutus::i::sender_i>(new amqp::md_exchange_t(host, port, user, password));
    }

    C_MOD_API void * new_amq_svr(void* md, const char* host, const int port, const char* user, const char* password)
    {
        if (!md)
        {
            PLOUTUS_LOGE("[py_mkt] new_amq_svr: market handle is null");
            return nullptr;
        }

        auto market = *(static_cast<std::shared_ptr<sender_i>*>(md));
        return new std::shared_ptr<ploutus::i::sender_i>(new amqp::md_server_t(host, port, user, password, market));
    }
#endif

#ifdef PLOUTUS_BUILD_ZMQ
    C_MOD_API void * new_zmq_md(const char* pub_addr, const char* svr_addr)
    {
        return new std::shared_ptr<ploutus::i::sender_i>(new zmq::md_exchange_t(pub_addr, svr_addr));
    }

    C_MOD_API void * new_zmq_svr(void* md, const char* svr_addr, const char* pub_addr)
    {
        if (!md)
        {
            PLOUTUS_LOGE("[py_mkt] new_zmq_svr: market handle is null");
            return nullptr;
        }

        auto market = *(static_cast<std::shared_ptr<sender_i>*>(md));
        return new std::shared_ptr<ploutus::i::sender_i>(new zmq::md_server_t(svr_addr, pub_addr, market));
    }
#endif

    C_MOD_API void * new_td(const char* ip, const char* broker, const char* user, const char* password, const char* product, const char* auth, const char* location, const char* investor, const char* appid, const char* authcode, const uint8_t type)
    {
        auto td = new std::shared_ptr<ploutus::i::sender_i>;
        switch (type)
        {
#ifdef PLOUTUS_BUILD_CTP
            case 0:
                (*td).reset(new ctp::td_exchange_t(ip, broker, user, password, appid, authcode));
                break;
#endif

#ifdef PLOUTUS_BUILD_USTP
            case 1:
                (*td).reset(new ustp::td_exchange_t(ip, broker, user, password, location, investor));
                break;
#endif

#ifdef PLOUTUS_BUILD_REM
            case 3:
                (*td).reset(new rem::td_exchange_t(ip, broker, user, password, location, investor, appid, authcode));
                break;
#endif

#ifdef PLOUTUS_BUILD_XTP
            case 4:
                (*td).reset(new xtp::td_exchange_t(ip, broker, user, password, location));
                break;
#endif

            default:
                return fail_td(td, "TD adapter not built or unknown type", type);
        }
        return td;
    }

    /** Ts 工厂：规则链 + 唯一账本 + 按单回报路由。 */
    C_MOD_API void * new_trade_server(void* td, bool allow_close_today)
    {
        assert(td);
        auto td_mkt = *(static_cast<std::shared_ptr<sender_i>*>(td));
        return new std::shared_ptr<sender_i>(trade_server_t::new_trade_server(td_mkt, allow_close_today));
    }

    /** 打开订单流水（须在 init_query 之前）；失败返回 false。 */
    C_MOD_API bool trade_server_open_journal(void* ts, const char* path)
    {
        if (!path || !path[0]) return false;
        return trade_server_from_handle(ts).open_journal(path);
    }

    C_MOD_API void trade_server_init_query(void* ts)
    {
        trade_server_from_handle(ts).init_query();
    }

    C_MOD_API void trade_server_reload_config(void* ts)
    {
        trade_server_from_handle(ts).reload_config();
    }

    C_MOD_API void trade_server_reload_position(void* ts)
    {
        trade_server_from_handle(ts).reload_position();
    }

    C_MOD_API void trade_server_log_position(void* ts, const char* contract)
    {
        trade_server_from_handle(ts).log_position(contract);
    }

    C_MOD_API const char* trade_server_pending_requests(void* ts)
    {
        try
        {
            ploutus::json::writer_t orders;
            orders.begin_object();
            for (const auto& pending : trade_server_from_handle(ts).pending_requests())
            {
                orders.field(std::to_string(pending.first), pending.second == trade_server_t::pending_request_t::place ? "place" : "cancel");
            }
            orders.end_object();
            thread_local std::string response;
            response = orders.str();
            return response.c_str();
        }
        catch (const std::exception& error)
        {
            PLOUTUS_LOGE("[py_mkt] pending requests query failed error={}", error.what());
            return nullptr;
        }
    }

    C_MOD_API void trade_server_reset_margin(void* ts, long diff)
    {
        trade_server_from_handle(ts).reset_margin(diff);
    }

    /** 停止交易：撤掉所有挂单，之后只接受纯平仓。在 Ts 工作线程上异步执行。 */
    C_MOD_API void trade_server_halt_trading(void* ts, const char* reason)
    {
        trade_server_from_handle(ts).halt_trading(reason ? reason : "");
    }

    C_MOD_API void trade_server_resume_trading(void* ts)
    {
        trade_server_from_handle(ts).resume_trading();
    }

    /**
     * 账户级关卡状态，JSON：halted、halt_reason、daily_pnl（柜台不报盈亏时为 null）、
     * counters（合约 → {orders, cancels}，本交易日报单 / 撤单笔数）。失败返回 nullptr。
     */
    C_MOD_API const char* trade_server_account_status(void* ts)
    {
        try
        {
            const auto status = trade_server_from_handle(ts).account_status();
            ploutus::json::writer_t result;
            result.begin_object();
            result.field("halted", status.halted);
            result.field("halt_reason", status.halt_reason);
            result.key("daily_pnl");
            if (status.daily_pnl)
            {
                result.value(*status.daily_pnl);
            }
            else
            {
                result.null();
            }
            result.key("counters").begin_object();
            for (const auto& item : status.counters)
            {
                result.key(item.first).begin_object();
                result.field("orders", static_cast<int64_t>(item.second.orders));
                result.field("cancels", static_cast<int64_t>(item.second.cancels));
                result.end_object();
            }
            result.end_object();
            result.end_object();
            thread_local std::string response;
            response = result.str();
            return response.c_str();
        }
        catch (const std::exception& error)
        {
            PLOUTUS_LOGE("[py_mkt] account status query failed error={}", error.what());
            return nullptr;
        }
    }

    /** 柜台连接状态，td_session_t::state_t 的值：0 断开、1 已连上、2 已登录、3 登录失败；失败返回 -1。 */
    C_MOD_API int trade_server_td_session_state(void* ts)
    {
        try
        {
            return static_cast<int>(trade_server_from_handle(ts).td_session_state());
        }
        catch (const std::exception& error)
        {
            PLOUTUS_LOGE("[py_mkt] td session state query failed error={}", error.what());
            return -1;
        }
    }

    /**
     * 停掉 Ts：之后的新单丢弃并记 ERROR，定时器作废，排队的任务处理完后 join 工作线程。幂等。
     * 不得在 Ts 工作线程上调用（如策略回报回调里），否则记 E 日志并直接返回。
     */
    C_MOD_API void trade_server_shutdown(void* ts)
    {
        try
        {
            trade_server_from_handle(ts).shutdown();
        }
        catch (const std::exception& error)
        {
            PLOUTUS_LOGE("[py_mkt] trade server shutdown failed error={}", error.what());
        }
    }

    /** 阻塞到 Ts 队列里的单和回报都处理完（汇总、关停前对齐用）。不得在 Ts 工作线程上调用。 */
    C_MOD_API void trade_server_wait_idle(void* ts)
    {
        try
        {
            trade_server_from_handle(ts).wait_idle();
        }
        catch (const std::exception& error)
        {
            PLOUTUS_LOGE("[py_mkt] trade server wait idle failed error={}", error.what());
        }
    }

    // 句柄与其它 Market 一样是 shared_ptr<sender_i>*，del_market 释放；要 signal_server_t 时 dynamic_pointer_cast
    C_MOD_API void * new_signal_server(void* md, bool multithread)
    {
        assert(md);
        auto md_mkt = *(static_cast<std::shared_ptr<sender_i>*>(md));
        return new std::shared_ptr<sender_i>(signal_server_t::new_signal_server(md_mkt, multithread));
    }

    /**
     * 多路行情主备合并。mds / names 各 count 个；各毫秒参数小于 0 时用 C++ 默认值，0 表示关闭该项。
     * 失败（无行情源、句柄为空）返回 nullptr 并记 E 日志。
     */
    C_MOD_API void* new_md_merger(void* mds[], const char* names[], size_t count,
        int64_t silence_alarm_ms, int64_t max_clock_skew_ms, int64_t stall_reset_ms, int64_t lag_alarm_ms)
    {
        try
        {
            std::vector<md_merger_t::source_t> sources;
            for (size_t i = 0; i < count; ++i)
            {
                if (!mds || !mds[i])
                {
                    PLOUTUS_LOGE("[py_mkt] new_md_merger: market handle is null index={}", i);
                    return nullptr;
                }

                const std::string name = names && names[i] ? names[i] : "md" + std::to_string(i);
                sources.emplace_back(name, *static_cast<std::shared_ptr<sender_i>*>(mds[i]));
            }

            md_merger_t::options_t options;
            auto apply = [](int64_t value, std::chrono::milliseconds& option)
            {
                if (value >= 0) option = std::chrono::milliseconds(value);
            };
            apply(silence_alarm_ms, options.silence_alarm);
            apply(max_clock_skew_ms, options.max_clock_skew);
            apply(stall_reset_ms, options.stall_reset);
            apply(lag_alarm_ms, options.lag_alarm);
            return new std::shared_ptr<sender_i>(std::make_shared<md_merger_t>(std::move(sources), options));
        }
        catch (const std::exception& error)
        {
            PLOUTUS_LOGE("[py_mkt] new_md_merger failed error={}", error.what());
            return nullptr;
        }
    }

    /** 各路统计，JSON 数组；字段同 md_merger_t::source_stats_t。句柄不是合并器时返回 nullptr。 */
    C_MOD_API const char* md_merger_stats(void* merger)
    {
        auto md = merger ? std::dynamic_pointer_cast<md_merger_t>(*static_cast<std::shared_ptr<sender_i>*>(merger)) : nullptr;
        if (!md)
        {
            PLOUTUS_LOGE("[py_mkt] md_merger_stats: handle is not a md merger");
            return nullptr;
        }

        ploutus::json::writer_t result;
        result.begin_array();
        for (const auto& item : md->stats())
        {
            result.begin_object();
            result.field("name", item.name);
            result.field("first", static_cast<uint64_t>(item.first));
            result.field("duplicate", static_cast<uint64_t>(item.duplicate));
            result.field("stale", static_cast<uint64_t>(item.stale));
            result.field("rejected", static_cast<uint64_t>(item.rejected));
            result.field("avg_lag_ms", static_cast<double>(item.avg_lag_ms));
            result.field("silent", static_cast<bool>(item.silent));
            result.field("last_tick_age_ms", static_cast<int64_t>(item.last_tick_age_ms));
            result.end_object();
        }
        result.end_array();

        thread_local std::string response;
        response = result.str();
        return response.c_str();
    }

    C_MOD_API void del_market(void* md)
    {
        delete static_cast<std::shared_ptr<ploutus::i::sender_i>*>(md);
    }

    /**
     * 运行时 engine：登记各组件，engine_shutdown 时按 策略 → Md → Ss → Ts → Td 停掉并 join 后台线程。
     * role 取值 0 策略、1 Md、2 Ss、3 Ts、4 Td。engine 复制一份 shared_ptr，Python 对象先释放也没关系。
     */
    C_MOD_API void* new_engine()
    {
        return new engine_t();
    }

    /** 登记 Market 句柄（Md / Td / Ss / Ts / 合并器 / 仿真 Md、Td，均为 shared_ptr<sender_i>*）。 */
    C_MOD_API bool engine_add_sender(void* engine, int role, void* handle, const char* name)
    {
        return engine_add_handle<sender_i>(engine, role, handle, name);
    }

    /** 登记 Pricer 句柄（Strategy、TdConsole 等，shared_ptr<receptor_i>*）。 */
    C_MOD_API bool engine_add_receptor(void* engine, int role, void* handle, const char* name)
    {
        return engine_add_handle<receptor_i>(engine, role, handle, name);
    }

    /** 关停全部登记的组件；幂等。不得在被登记组件自己的线程上调用（如策略回调里）。 */
    C_MOD_API void engine_shutdown(void* engine)
    {
        if (engine) static_cast<engine_t*>(engine)->shutdown();
    }

    C_MOD_API bool engine_is_shut_down(void* engine)
    {
        return engine && static_cast<engine_t*>(engine)->is_shut_down();
    }

    C_MOD_API void del_engine(void* engine)
    {
        delete static_cast<engine_t*>(engine);
    }
}
