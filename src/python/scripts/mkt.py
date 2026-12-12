# -*- coding: utf-8 -*-
'''
2026 Hvate
All rights reserved.

mkt — 行情与交易接入：Md/Td（柜台或回放）、Ss（信号服务）、Ts（交易服务）、MdMerger（多路行情主备）及 AMQP/ZMQ 行情。

Ts 对应 C++ trade_server_t：规则链 + 唯一账本 + 按单回报路由，外部并发安全；
配置入口为 reload_config / reload_position / reset_margin / log_position；
运维入口为 halt_trading / resume_trading / account_status / td_session_state。

Engine 对应 C++ runtime::engine_t：登记各组件，shutdown() 时按 策略 → Md → Ss → Ts → Td
停掉并 join 后台线程。进程退出前应当调用；忘了调时 atexit 兜底。
'''

import json
import os
import atexit
import weakref

from .c_mod import c_mod
from ctypes import *
from . import log
from .simulator import SimMd, SimTd, TdPats, TdMarket, MdReplayer

def _require_handle(handle, what):
    if not handle:
        raise RuntimeError(
            '%s: native handle is NULL (adapter missing from libc_mod build, '
            'e.g. CTP vendor SDK not under src/adapters/ctp). '
            'See log lines above; use bash scripts/run-ploutus.sh from repo root.' % what)

# 还没释放的 Engine 和 Ts，解释器退出时由 _shutdown_at_exit 兜底关停
_live_engines = weakref.WeakSet()
_live_trade_servers = weakref.WeakSet()

def _shutdown_at_exit():
    # 先按依赖顺序关停各 Engine；没登记到 Engine 的 Ts 也停掉工作线程，
    # 免得它在进程静态析构期间还在处理排队的单（C++ demo 的退出崩溃就是这么来的）
    for engine in list(_live_engines):
        try:
            engine.shutdown()
        except Exception as error:
            log.erro('[mkt] engine shutdown at exit failed error=%s' % error)
    for ts in list(_live_trade_servers):
        try:
            ts.shutdown()
        except Exception as error:
            log.erro('[mkt] trade server shutdown at exit failed error=%s' % error)

atexit.register(_shutdown_at_exit)

class Market(object):
    def __del__(self):
        handle = getattr(self, '_as_parameter_', None)
        if not handle:
            return
        del_market = c_mod.del_market
        del_market.restype = None
        del_market.argtypes = [c_void_p]
        del_market(handle)

class Ss(Market):
    def __init__(self, md, multithread = True):
        if not isinstance(md, Market) and not isinstance(md, SimMd):
            raise ArgumentError()
        new_signal_server = c_mod.new_signal_server
        new_signal_server.restype = c_void_p
        new_signal_server.argtypes = [c_void_p, c_bool]
        self._as_parameter_ = new_signal_server(md, multithread)

class Ts(Market):
    """交易服务：Ts(td) 构造时自动 init_query；下单由策略侧 send(PLC_ORD, receptor) 发起。

    journal：订单流水文件路径（每个账户每个交易日一个）。给出时在 init_query 之前打开，
    重启后 Ts 单号接着编、旧挂单挂回原策略；实盘应当给出，模拟柜台可不给。
    """
    def __init__(self, td, allow_close_today = True, journal = None):
        if not isinstance(td, Market) and not isinstance(td, SimTd):
            raise ArgumentError()
        new_trade_server = c_mod.new_trade_server
        new_trade_server.restype = c_void_p
        new_trade_server.argtypes = [c_void_p, c_bool]
        self._as_parameter_ = new_trade_server(td, allow_close_today)
        _live_trade_servers.add(self)
        if journal:
            journal_dir = os.path.dirname(os.path.abspath(journal))
            if not os.path.isdir(journal_dir):
                os.makedirs(journal_dir)
            open_journal = c_mod.trade_server_open_journal
            open_journal.restype = c_bool
            open_journal.argtypes = [c_void_p, c_char_p]
            if not open_journal(self._as_parameter_, journal.encode()):
                raise RuntimeError("无法打开订单流水: " + journal)
        if not isinstance(td, (TdRander, SimTd)):
            trade_server_init_query = c_mod.trade_server_init_query
            trade_server_init_query.restype = None
            trade_server_init_query.argtypes = [c_void_p]
            trade_server_init_query(self._as_parameter_)

    def wait_idle(self):
        """阻塞到 Ts 队列里的单和回报都处理完：回放跑完后先调它，再看持仓和盈亏。不得在策略回调里调用。"""
        wait_idle = c_mod.trade_server_wait_idle
        wait_idle.restype = None
        wait_idle.argtypes = [c_void_p]
        wait_idle(self._as_parameter_)

    def shutdown(self):
        """停掉 Ts：之后的新单丢弃并记 ERROR，排队的单和回报处理完后 join 工作线程。幂等。

        不平仓、不撤单，需要的话先 halt_trading。不得在策略回调里调用。
        和 Md / Ss / 策略一起用时用 Engine.shutdown()，它会按顺序先停策略和行情。
        """
        handle = getattr(self, '_as_parameter_', None)
        if not handle:
            return
        shutdown = c_mod.trade_server_shutdown
        shutdown.restype = None
        shutdown.argtypes = [c_void_p]
        shutdown(handle)

    def pending_requests(self):
        """返回尚待柜台确认的请求，键为系统订单号，值为 place 或 cancel。"""
        query = c_mod.trade_server_pending_requests
        query.restype = c_char_p
        query.argtypes = [c_void_p]
        response = query(self._as_parameter_)
        if response is None:
            raise RuntimeError("无法查询待核对订单")
        return {int(key): kind for key, kind in json.loads(response).items()}

    def reload_config(self):
        trade_server_reload_config = c_mod.trade_server_reload_config
        trade_server_reload_config.restype = None
        trade_server_reload_config.argtypes = [c_void_p]
        trade_server_reload_config(self._as_parameter_)

    def reload_position(self):
        trade_server_reload_position = c_mod.trade_server_reload_position
        trade_server_reload_position.restype = None
        trade_server_reload_position.argtypes = [c_void_p]
        trade_server_reload_position(self._as_parameter_)

    def log_position(self, contract):
        trade_server_log_position = c_mod.trade_server_log_position
        trade_server_log_position.restype = None
        trade_server_log_position.argtypes = [c_void_p, c_char_p]
        trade_server_log_position(self._as_parameter_, str.encode(contract.strip()))

    def reset_margin(self, diff=0):
        trade_server_reset_margin = c_mod.trade_server_reset_margin
        trade_server_reset_margin.restype = None
        trade_server_reset_margin.argtypes = [c_void_p, c_long]
        trade_server_reset_margin(self._as_parameter_, diff)

    # td_session_state() 的返回值，与 order_t.proto 的 td_session_t.state_t 一致
    TD_DISCONNECTED = 0
    TD_CONNECTED = 1
    TD_LOGGED_IN = 2
    TD_LOGIN_FAILED = 3

    def halt_trading(self, reason=''):
        """停止交易：撤掉 Ts 的所有挂单，之后只接受纯平仓，含开仓量的单拒 TRADING_HALTED。

        在 Ts 工作线程上异步执行，返回时撤单可能还没发出；之后的 account_status 会看到停止状态。
        """
        halt = c_mod.trade_server_halt_trading
        halt.restype = None
        halt.argtypes = [c_void_p, c_char_p]
        if isinstance(reason, type(u'')):
            reason = reason.encode('utf-8')
        halt(self._as_parameter_, reason)

    def resume_trading(self):
        """恢复交易。亏损熔断后要恢复，先调大 risk.conf 的 max_daily_loss 并 reload_config，否则下次资金查询会再停。"""
        resume = c_mod.trade_server_resume_trading
        resume.restype = None
        resume.argtypes = [c_void_p]
        resume(self._as_parameter_)

    def account_status(self):
        """账户级关卡状态：dict，键为 halted、halt_reason、daily_pnl（柜台不报盈亏时为 None）、
        counters（合约 -> {'orders': 报单笔数, 'cancels': 撤单笔数}，本交易日）。"""
        query = c_mod.trade_server_account_status
        query.restype = c_char_p
        query.argtypes = [c_void_p]
        response = query(self._as_parameter_)
        if response is None:
            raise RuntimeError("无法查询账户状态")
        return json.loads(response)

    def td_session_state(self):
        """柜台连接状态：Ts.TD_DISCONNECTED / TD_CONNECTED / TD_LOGGED_IN / TD_LOGIN_FAILED。
        Td 不报连接状态时一直是 TD_LOGGED_IN；不是 TD_LOGGED_IN 时新单拒 TD_DISCONNECTED。"""
        query = c_mod.trade_server_td_session_state
        query.restype = c_int
        query.argtypes = [c_void_p]
        state = query(self._as_parameter_)
        if state < 0:
            raise RuntimeError("无法查询柜台连接状态")
        return state

class Engine(object):
    """运行时 engine：登记 Md / Td / Ss / Ts / 策略，shutdown() 时按 策略 → Md → Ss → Ts → Td
    停掉并 join 各自的后台线程（Ts 先把排队的单和回报处理完）。

    用法：engine = Engine(); md = engine.add_md(Md(...)); ...; 结束前 engine.shutdown()。
    忘了调 shutdown 时，对象释放或解释器退出（atexit）时兜底关停。
    shutdown 不平仓、不撤单，需要的话先自己做（例如 Ts.halt_trading）；不得在策略回调里调用。
    engine 持有各组件的一份引用，Python 对象先释放也没关系；shutdown 之后再登记抛 RuntimeError。
    """
    # 与 C++ engine_t::role_t 的声明顺序一致，也是关停顺序
    STRATEGY = 0
    MD = 1
    SIGNAL = 2
    TRADE = 3
    TD = 4

    def __init__(self):
        new_engine = c_mod.new_engine
        new_engine.restype = c_void_p
        new_engine.argtypes = []
        self._as_parameter_ = new_engine()
        _require_handle(self._as_parameter_, 'Engine')
        _live_engines.add(self)

    def _add(self, role, component, name, receptor):
        handle = getattr(component, '_as_parameter_', None)
        if not handle:
            raise ValueError('Engine: component has no native handle: %r' % (component,))
        add = c_mod.engine_add_receptor if receptor else c_mod.engine_add_sender
        add.restype = c_bool
        add.argtypes = [c_void_p, c_int, c_void_p, c_char_p]
        if isinstance(name, type(u'')):
            name = name.encode('utf-8')
        if not add(self._as_parameter_, role, handle, name or b''):
            raise RuntimeError('Engine: cannot register component (already shut down?), see log')
        return component

    def add_md(self, md, name='md'):
        """登记行情：Md / MdMerger / MdReplayer / AmqMd / ZmqMd 等，原样返回。"""
        return self._add(Engine.MD, md, name, False)

    def add_td(self, td, name='td'):
        """登记柜台：Td / TdRander / TdMarket / TdPats 等，原样返回。"""
        return self._add(Engine.TD, td, name, False)

    def add_ss(self, ss, name='ss'):
        return self._add(Engine.SIGNAL, ss, name, False)

    def add_ts(self, ts, name='ts'):
        return self._add(Engine.TRADE, ts, name, False)

    def add_strategy(self, strategy, name='strategy'):
        """登记 prc 里的策略类对象（Strategy、TdConsole 等），原样返回。"""
        return self._add(Engine.STRATEGY, strategy, name, True)

    def shutdown(self):
        """按 策略 → Md → Ss → Ts → Td 关停并 join 后台线程。幂等。"""
        handle = getattr(self, '_as_parameter_', None)
        if not handle:
            return
        shutdown = c_mod.engine_shutdown
        shutdown.restype = None
        shutdown.argtypes = [c_void_p]
        shutdown(handle)

    def is_shut_down(self):
        handle = getattr(self, '_as_parameter_', None)
        if not handle:
            return True
        query = c_mod.engine_is_shut_down
        query.restype = c_bool
        query.argtypes = [c_void_p]
        return query(handle)

    def __del__(self):
        handle = getattr(self, '_as_parameter_', None)
        if not handle:
            return
        self._as_parameter_ = None
        # 析构时没关停过就先关停
        del_engine = c_mod.del_engine
        del_engine.restype = None
        del_engine.argtypes = [c_void_p]
        del_engine(handle)

class Td(Market):
    CTP = 0
    USTP = 1
    REM = 3
    XTP = 4

    def __init__(self, ip, broker, user, password, product = '', auth = '', location = '', investor = '', appid = '', authcode = '', type = CTP):
        new_td = c_mod.new_td
        new_td.restype = c_void_p
        new_td.argtypes = [c_char_p, c_char_p, c_char_p, c_char_p, c_char_p, c_char_p, c_char_p, c_char_p, c_char_p, c_char_p, c_uint8]
        self._as_parameter_ = new_td(
            str.encode(ip.strip()),
            str.encode(broker.strip()),
            str.encode(user.strip()),
            str.encode(password.strip()),
            str.encode(product.strip()),
            str.encode(auth.strip()),
            str.encode(location.strip()),
            str.encode(investor.strip()),
            str.encode(appid.strip()),
            str.encode(authcode.strip()),
            type)

class Md(Market):
    CTP = 0
    USTP = 1
    REM = 4
    XTP = 5
    OES = 6
    SIPUI = 7
    REMD = 8
    GXL2 = 9
    GXL2P = 10
    DCEL2 = 11
    OESCAP = 12
    USTPL2 = 13

    def __init__(self, ip, broker = '', user = '', password = '', location = '', type = CTP):
        new_md = c_mod.new_md
        new_md.restype = c_void_p
        new_md.argtypes = [c_char_p, c_char_p, c_char_p, c_char_p, c_char_p, c_uint8]
        self._as_parameter_ = new_md(
            str.encode(ip.strip()),
            str.encode(broker.strip()),
            str.encode(user.strip()),
            str.encode(password.strip()),
            str.encode(location.strip()),
            type)
        _require_handle(self._as_parameter_, 'Md(type=%s)' % type)

class MdMerger(Market):
    """多路行情主备合并（C++ md_merger_t，见 docs/MD_FAILOVER.md）。

    同一合约同时订阅每一路行情，每个 tick 用最先到达的那一路，其余路的同一 tick 丢弃；
    任一路断线、卡住或变慢时，其他路自然接上。用法与单路行情相同：Ss(MdMerger([...]))。

    sources：行情对象列表，元素为 md 或 (名字, md)；名字只用于日志和统计，缺省为 md0、md1……
    各 *_ms 参数为 None 时用 C++ 默认值（断流告警 5000、时钟偏差 1800000、基准重置 10000、
    落后告警 1000），0 表示关闭该项。回放历史行情时应设 max_clock_skew_ms=0。
    """
    def __init__(self, sources, silence_alarm_ms = None, max_clock_skew_ms = None,
                 stall_reset_ms = None, lag_alarm_ms = None):
        names = []
        handles = []
        for i, item in enumerate(sources):
            if isinstance(item, tuple):
                name, md = item
            else:
                name, md = 'md%d' % i, item
            if not isinstance(md, Market) and not isinstance(md, SimMd):
                raise ArgumentError('MdMerger: source %d is not a market' % i)
            _require_handle(md._as_parameter_, 'MdMerger source %s' % name)
            names.append(str.encode(name))
            handles.append(md._as_parameter_)
        if not handles:
            raise ValueError('MdMerger: at least one source is required')

        def option(value):
            return -1 if value is None else int(value)

        count = len(handles)
        new_md_merger = c_mod.new_md_merger
        new_md_merger.restype = c_void_p
        new_md_merger.argtypes = [POINTER(c_void_p), POINTER(c_char_p), c_size_t,
                                  c_int64, c_int64, c_int64, c_int64]
        self._as_parameter_ = new_md_merger(
            (c_void_p * count)(*handles),
            (c_char_p * count)(*names),
            count,
            option(silence_alarm_ms),
            option(max_clock_skew_ms),
            option(stall_reset_ms),
            option(lag_alarm_ms))
        _require_handle(self._as_parameter_, 'MdMerger')

    def stats(self):
        """各路统计列表：name、first（最先送达并下发）、duplicate、stale、rejected、
        avg_lag_ms、silent（是否断流告警中）、last_tick_age_ms（从未收到为 -1）。"""
        md_merger_stats = c_mod.md_merger_stats
        md_merger_stats.restype = c_char_p
        md_merger_stats.argtypes = [c_void_p]
        response = md_merger_stats(self._as_parameter_)
        if response is None:
            raise RuntimeError('MdMerger.stats failed; see log')
        return json.loads(response.decode('utf-8'))

class TdRander(Market):
    """随机模拟柜台：每单抽一次 u ~ [0, 1)，u < reject_rate 拒单（NEW 后直接 REJECT），
    否则 u >= pass_rate 撤单，其余成交；所以成交概率是 max(0, pass_rate - reject_rate)。
    seed 非零时序列可复现。"""
    def __init__(self, seed = 0, pass_rate = 1, reject_rate = 0):
        if not 0 <= reject_rate <= 1:
            raise ValueError("reject_rate 须在 [0, 1]: %r" % (reject_rate,))
        new_td_rander = c_mod.new_td_rander
        new_td_rander.restype = c_void_p
        new_td_rander.argtypes = [c_uint, c_double, c_double]
        self._as_parameter_ = new_td_rander(
            int(seed),
            float(pass_rate),
            float(reject_rate))

class AmqMd(Market):
    def __init__(self, host, port, user, password):
        new_amq_md = c_mod.new_amq_md
        new_amq_md.restype = c_void_p
        new_amq_md.argtypes = [c_char_p, c_int, c_char_p, c_char_p]
        self._as_parameter_ = new_amq_md(
            str.encode(host.strip()),
            port,
            str.encode(user.strip()),
            str.encode(password.strip()))
        _require_handle(self._as_parameter_, 'AmqMd')

class AmqSvr(Market):
    def __init__(self, market, host, port, user, password):
        if not isinstance(market, Market):
            raise ArgumentError()
        _require_handle(market._as_parameter_, 'AmqSvr market')
        new_amq_svr = c_mod.new_amq_svr
        new_amq_svr.restype = c_void_p
        new_amq_svr.argtypes = [c_void_p, c_char_p, c_int, c_char_p, c_char_p]
        self._as_parameter_ = new_amq_svr(
            market._as_parameter_,
            str.encode(host.strip()),
            port,
            str.encode(user.strip()),
            str.encode(password.strip()))
        _require_handle(self._as_parameter_, 'AmqSvr')

class ZmqMd(Market):
    def __init__(self, pub_addr, svr_addr):
        new_zmq_md = c_mod.new_zmq_md
        new_zmq_md.restype = c_void_p
        new_zmq_md.argtypes = [c_char_p, c_char_p]
        self._as_parameter_ = new_zmq_md(
            str.encode(pub_addr.strip()),
            str.encode(svr_addr.strip()))

class ZmqSvr(Market):
    def __init__(self, market, svr_addr, pub_addr):
        if not isinstance(market, Market):
            raise ArgumentError()
        _require_handle(market._as_parameter_, 'ZmqSvr market')
        new_zmq_svr = c_mod.new_zmq_svr
        new_zmq_svr.restype = c_void_p
        new_zmq_svr.argtypes = [c_void_p, c_char_p, c_char_p]
        self._as_parameter_ = new_zmq_svr(
            market._as_parameter_,
            str.encode(svr_addr.strip()),
            str.encode(pub_addr.strip()))
        _require_handle(self._as_parameter_, 'ZmqSvr')

