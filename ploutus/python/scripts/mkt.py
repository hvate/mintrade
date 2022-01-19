'''
2014 Zhenyu Wu
All rights reserved.
'''

from .c_mod import c_mod
from ctypes import *
from . import log
from simulator import *

class Market(object):
    def __del__(self):
        del_market = c_mod.del_market
        del_market.restype = None
        del_market.argtypes = [c_void_p]
        del_market(self._as_parameter_)

class Ss(Market):
    def __init__(self, md, multithread=True):
        if not isinstance(md, Market) and not isinstance(md, SimMd):
            raise ArgumentError()
        new_signal_server = c_mod.new_signal_server
        new_signal_server.restype = c_void_p
        new_signal_server.argtypes = [c_void_p, c_bool]
        self._as_parameter_ = new_signal_server(md, multithread)

class Ts(Market):
    def __init__(self, td, allow_close_today = True):
        if not isinstance(td, Market) and not isinstance(td, SimTd):
            raise ArgumentError()
        new_trade_server = c_mod.new_trade_server
        new_trade_server.restype = c_void_p
        new_trade_server.argtypes = [c_void_p, c_bool]
        self._as_parameter_ = new_trade_server(td, allow_close_today)
        if not isinstance(td, TdRander):
            trade_server_init_query = c_mod.trade_server_init_query
            trade_server_init_query.restype = None
            trade_server_init_query.argtype = [c_void_p]
            trade_server_init_query(self._as_parameter_)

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
        trade_server_reset_margin.argtypes = [c_long]
        trade_server_reset_margin(self._as_parameter_, diff)

class Qd(Market):
    def __init__(self, ip, broker, user, password, product='', auth=''):
        new_lts_qd = c_mod.new_lts_qd
        new_lts_qd.restype = c_void_p
        new_lts_qd.argtypes = [c_char_p, c_char_p, c_char_p, c_char_p, c_char_p, c_char_p]
        self._as_parameter_ = new_lts_qd(
            str.encode(ip.strip()),
            str.encode(broker.strip()),
            str.encode(user.strip()),
            str.encode(password.strip()),
            str.encode(product.strip()),
            str.encode(auth.strip()))

class Td(Market):
    WIND= 11
    XTP = 10
    REM = 9
    X1TD = 6
    XSPEED = 5
    USTP = 3
    LTS = 1
    CTP = 0
    def __init__(self, ip, broker, user, password, product='', auth='', location='', investor='', appid='', authcode='', type=CTP):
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
    USTPL2 = 30
    OESCAP = 29
    DCEL2 = 28
    GXL2P = 27
    GXL2 = 26
    HXMD = 25
    REMD = 24
    SIPUI = 23
    OES = 22
    GVA = 20
    MA = 13
    WIND_HIGH=12
    XTP = 10
    REM = 9
    XSPEED_L2 = 6
    XSPEED = 5
    HTJS = 4
    USTP = 3
    LTS_L2 = 2
    LTS = 1
    CTP = 0
    def __init__(self, ip, broker='', user='', password='', location='', type=CTP):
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

class TdRander(Market):
    def __init__(self, seed=0, pass_rate=1):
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

class AmqSvr(Market):
    def __init__(self, market, host, port, user, password):
        if not isinstance(market, Market):
            raise ArgumentError
        new_amq_svr = c_mod.new_amq_svr
        new_amq_svr.restype = c_void_p
        new_amq_svr.argtypes = [c_void_p, c_char_p, c_int, c_char_p, c_char_p]
        self._as_parameter_ = new_amq_svr(
            market,
            str.encode(host.strip()),
            port,
            str.encode(user.strip()),
            str.encode(password.strip()))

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
            raise ArgumentError
        new_zmq_svr = c_mod.new_zmq_svr
        new_zmq_svr.restype = c_void_p
        new_zmq_svr.argtypes = [c_void_p, c_char_p, c_char_p]
        self._as_parameter_ = new_zmq_svr(
            market,
            str.encode(svr_addr.strip()),
            str.encode(pub_addr.strip()))

