# -*- coding: utf-8 -*-
'''
2026 Hvate
All rights reserved.

mkt — 行情与交易接入：Md/Td（柜台或回放）、Ss（信号服务）、Ts（交易服务）及 AMQP/ZMQ 行情。

Ts 对应 C++ trade_server_t：规则链 + 唯一账本 + 按单回报路由，外部并发安全；
配置入口为 reload_config / reload_position / reset_margin / log_position。
'''

import json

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
    """交易服务：Ts(td) 构造时自动 init_query；下单由策略侧 send(PLC_ORD, receptor) 发起。"""
    def __init__(self, td, allow_close_today = True):
        if not isinstance(td, Market) and not isinstance(td, SimTd):
            raise ArgumentError()
        new_trade_server = c_mod.new_trade_server
        new_trade_server.restype = c_void_p
        new_trade_server.argtypes = [c_void_p, c_bool]
        self._as_parameter_ = new_trade_server(td, allow_close_today)
        if not isinstance(td, (TdRander, SimTd)):
            trade_server_init_query = c_mod.trade_server_init_query
            trade_server_init_query.restype = None
            trade_server_init_query.argtypes = [c_void_p]
            trade_server_init_query(self._as_parameter_)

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

class Td(Market):
    CTP = 0
    USTP = 1
    X1TD = 2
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
    XSPEED = 2
    XSPEED_L2 = 3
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

class TdRander(Market):
    def __init__(self, seed = 0, pass_rate = 1):
        new_td_rander = c_mod.new_td_rander
        new_td_rander.restype = c_void_p
        new_td_rander.argtypes = [c_uint, c_double]
        self._as_parameter_ = new_td_rander(
            int(seed),
            float(pass_rate))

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

