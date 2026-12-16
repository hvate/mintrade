# -*- coding: utf-8 -*-
'''
2026 Hvate
All rights reserved.

prc — 策略与 Research 层（对应 src/core/pricer/）：Strategy、PricerX、TickDumper、QueryDumper 等。

Strategy 经 Ts 下单（Ts 编排规则链 + 唯一账本 + 按单回报路由），回报由 send(..., receptor) 按单路由。
PricerX 不经 Ts，PLC_ORD 直接到 Td。策略账由 position_monitor_t 本地增量维护，不回头查 Ts。

Query callbacks (PricerX / CallbackTrader recv): POS_STS and CUSCAP_STS deliver query_position_t /
query_customercapital_t even when the TD query fails. Check query_result_failed(response) before
treating empty info as zero position or capital (optional succeed=false, like commission.succeed).
Rebuild ploutus so query_t_pb2 includes succeed after query_t.proto changes.

柜台连接状态（TD_SESSION）以 td_session_t 交给 recv：经 Ts 下过单的回调对象在柜台断开 / 重新登录时收到；
state 不是 td_session_t.LOGGED_IN 期间经 Ts 的新单会被拒（TD_DISCONNECTED）。
'''

import warnings
from .protobuf.order_t_pb2 import *
from .protobuf.query_t_pb2 import *
from .protobuf.market_data_t_pb2 import *
from .protobuf.subscription_t_pb2 import *

from ctypes import *
from .c_mod import c_mod
from .mkt import Market
from .db import FileSysDb
from . import log
from .simulator import SimMd

new_td_console = c_mod.new_td_console
new_td_console.restype = c_void_p
new_td_console.argtypes = [c_void_p]

# Ss+Td 模式：ss 为 signal_server_t（Python Market 包装），td 为 trade sender。
new_td_console_md = c_mod.new_td_console_md
new_td_console_md.restype = c_void_p
new_td_console_md.argtypes = [c_void_p, c_void_p]

td_console_place_order = c_mod.td_console_place_order
td_console_place_order.restype = None
td_console_place_order.argtypes = [c_void_p, c_char_p, c_double, c_int64, c_int32, c_int32, c_int]

td_console_place_losswin_order = c_mod.td_console_place_losswin_order
td_console_place_losswin_order.restype = None
td_console_place_losswin_order.argtypes = [c_void_p, c_char_p, c_int64, c_double, c_double, c_double,c_double,c_int]

td_console_cancel_order = c_mod.td_console_cancel_order
td_console_cancel_order.restype = None
td_console_cancel_order.argtypes = [c_void_p, c_uint64, c_char_p]

td_console_change_position = c_mod.td_console_change_position
td_console_change_position.restype = None
td_console_change_position.argtypes = [c_void_p, c_char_p, c_int64, c_char_p, c_int64]

td_console_flat_order = c_mod.td_console_flat_order
td_console_flat_order.restype = None
td_console_flat_order.argtypes = [c_void_p]

td_console_add_contract = c_mod.td_console_add_contract
td_console_add_contract.restype = None
td_console_add_contract.argtypes = [c_void_p, c_char_p, c_char_p,c_int]

td_console_place_limit_order = c_mod.td_console_place_limit_order
td_console_place_limit_order.restype = None
td_console_place_limit_order.argtypes = [c_void_p, c_char_p, c_int64, c_double, c_int32]

td_console_query_order = c_mod.td_console_query_order
td_console_query_order.restype = None
td_console_query_order.argtypes = [c_void_p, c_char_p, c_int32]

cb_query_order = c_mod.cb_query_order
cb_query_order.restype = None
cb_query_order.argtypes = [c_void_p, c_void_p, c_int32]

new_tick_dumper = c_mod.new_tick_dumper
new_tick_dumper.restype = c_void_p
new_tick_dumper.argtypes = [c_void_p, c_void_p, c_char_p, c_int]

new_cond_trader = c_mod.new_cond_trader
new_cond_trader.restype = c_void_p
new_cond_trader.argtypes = [c_void_p, c_void_p, c_char_p, c_char_p, c_uint64, c_char_p, c_char_p]

cond_trader_status = c_mod.cond_trader_status
cond_trader_status.restype = c_int
cond_trader_status.argtypes = [c_void_p]

cond_trader_filled = c_mod.cond_trader_filled
cond_trader_filled.restype = c_int64
cond_trader_filled.argtypes = [c_void_p]

new_strategy = c_mod.new_strategy
new_strategy.restype = c_void_p
new_strategy.argtypes = [c_char_p, c_char_p, c_void_p, c_void_p]

start_strategy = c_mod.start_strategy
start_strategy.restype = None
start_strategy.argtypes = [c_void_p]

freeze_strategy = c_mod.freeze_strategy
freeze_strategy.restype = None
freeze_strategy.argtypes = [c_void_p]

unfreeze_strategy = c_mod.unfreeze_strategy
unfreeze_strategy.restype = None
unfreeze_strategy.argtypes = [c_void_p]

stop_strategy = c_mod.stop_strategy
stop_strategy.restype = None
stop_strategy.argtypes = [c_void_p]

show_strategy_status = c_mod.show_strategy_status
show_strategy_status.restype = None
show_strategy_status.argtypes = [c_void_p]

show_strategy_position = c_mod.show_strategy_position
show_strategy_position.restype = None
show_strategy_position.argtypes =[c_void_p]

show_strategy_pnl = c_mod.show_strategy_pnl
show_strategy_pnl.restype = None
show_strategy_pnl.argtypes =[c_void_p]

show_strategy_param = c_mod.show_strategy_param
show_strategy_param.restype = None
show_strategy_param.argtypes =[c_void_p]

set_strategy_max_loss = c_mod.set_strategy_max_loss
set_strategy_max_loss.restype = None
set_strategy_max_loss.argtypes = [c_void_p, c_double]

set_strategy_trade_size = c_mod.set_strategy_trade_size
set_strategy_trade_size.restype = None
set_strategy_trade_size.argtypes = [c_void_p, c_int]

del_pricer = c_mod.del_pricer
del_pricer.restype = None
del_pricer.argtypes = [c_void_p]

new_signal_dumper = c_mod.new_signal_dumper
new_signal_dumper.restype = c_void_p
new_signal_dumper.argtypes = [c_void_p, c_char_p, c_char_p, c_char_p]

new_model_dumper = c_mod.new_model_dumper
new_model_dumper.restype = c_void_p
new_model_dumper.argtypes = [c_void_p, c_char_p]

print_dumper_stat = c_mod.print_dumper_stat
print_dumper_stat.restype = None
print_dumper_stat.argtypes = [c_void_p]

new_query_dumper = c_mod.new_query_dumper
new_query_dumper.restype = c_void_p
new_query_dumper.argtypes = [c_void_p, c_void_p, c_char_p]

query_dumper_query = c_mod.query_dumper_query
query_dumper_query.restype = None
query_dumper_query.argtypes = [c_void_p, c_int, c_char_p]

def query_result_failed(response):
    """True when a query response indicates TD failure (succeed=false)."""
    if isinstance(response, query_commission_result):
        return not response.succeed
    if isinstance(response, (query_position_t, query_customercapital_t)):
        return response.HasField('succeed') and not response.succeed
    return False

class Pricer(object):
    def __del__(self):
        p = getattr(self, '_as_parameter_', None)
        if p is not None:
            del_pricer(p)

class ModelDumper(Pricer):
    def __init__(self, ss, filename):
        
        self._as_parameter_ = new_model_dumper(
            ss,
            str.encode(filename.strip()))

class SignalDumper(Pricer):
    def __init__(self, ss, filename, stime = "09:00:00", etime = "15:00:00"):
        self._as_parameter_ = new_signal_dumper(
            ss,
            stime,
            etime,
            str.encode(filename.strip()))

    def print_stat(self):
        print_dumper_stat(self._as_parameter_);

class Strategy(Pricer):
    """regression_t 策略包装：ts 为 mkt.Ts，ss 为 mkt.Ss；下单经 Ts，仓位账本地维护。"""
    def __init__(self, strategy_name, tradingday, ts, ss):
        self._as_parameter_ = new_strategy(
            strategy_name,
            tradingday,
            ts, 
            ss)
        
    def start(self):
        start_strategy(self._as_parameter_)

    def freeze(self):
        freeze_strategy(self._as_parameter_)

    def unfreeze(self):
        unfreeze_strategy(self._as_parameter_)

    def stop(self):
        stop_strategy(self._as_parameter_)

    def show_status(self):
        show_strategy_status(self._as_parameter_)

    def show_position(self):
        show_strategy_position(self._as_parameter_)

    def show_pnl(self):
        show_strategy_pnl(self._as_parameter_)

    def show_param(self):
        show_strategy_param(self._as_parameter_)

    def set_max_loss(self, max_loss):
        set_strategy_max_loss(
            self._as_parameter_,
            float(max_loss))

    def set_trade_size(self, trade_size):
        set_strategy_trade_size(
            self._as_parameter_,
            int(trade_size))
        
class Tcon(Pricer):
    """交易控制台。td 为 Td sender（Market）；Ss+Td 时传入 ss/md（signal_server_t 的 Market 包装）。"""
    IOC = 0
    GFD = 1
    OPEN = 0
    CLOSE = 1
    CLOSE_TODAY = 2
    CLOSE_YESTERDAY = 3
    QUERY_ORDER_DEPTH =  0
    QUERY_ORDER_INSTR = 1
    QUERY_ORDER_COMMISS = 2
    QUERY_ORDER_POSITION = 3

    def __init__(self, td, md=None, ss=None):
        ss_mkt = ss if ss is not None else md
        if ss_mkt is None:
            if not isinstance(td, Market):
                raise ArgumentError()
            self._as_parameter_ = new_td_console(td)
        else:
            if not isinstance(td, Market):
                raise ArgumentError()
            if not isinstance(ss_mkt, Market):
                raise ArgumentError()
            self._as_parameter_ = new_td_console_md(ss_mkt, td)
            if not self._as_parameter_:
                raise RuntimeError('Tcon: md / ss must be a signal server (mkt.Ss), see log')

    NORMAL = 0
    ETF = 1

    def place_order(self, instr, price, volume, time_condition, direction, oper = NORMAL):
        td_console_place_order(
                self._as_parameter_,
                str.encode(instr.strip()),
                float(price),
                int(volume),
                int(time_condition),
                int(direction),
                int(oper))

    def test_place_order(self, instr, price, volume, thread_num = 20, oper = NORMAL):
        td_test_place_order = c_mod.td_test_place_order
        td_test_place_order.restype = None
        td_test_place_order.argtypes = [c_void_p, c_char_p, c_double, c_uint64, c_int32, c_int32, c_int, c_int]
        td_test_place_order(
            self._as_parameter_,
            str.encode(instr.strip()),
            float(price),
            int(volume),
            Tcon.GFD,
            Tcon.OPEN,
            int(thread_num),
            int(oper)
            )

    def place_losswin_limit_order(self,instr, volume, target_price, profit_px, loss_px):
        td_console_place_losswin_order(
            self._as_parameter_,
            str.encode(instr),
            int(volume),
            float(target_price), 
            float(profit_px),
            float(loss_px),
            0,
            1)

    def place_losswin_market_order(self,instr, volume, profit_px, loss_px):
        td_console_place_losswin_order(
            self._as_parameter_,
            str.encode(instr),
            int(volume),
            0, 
            float(profit_px),
            float(loss_px),
            0,
            2)

    def place_losswin_win_order(self, instr, volume, filled_price, profit_px, loss_px):
        td_console_place_losswin_order(
            self._as_parameter_,
            str.encode(instr),
            int(volume),
            0,
            float(profit_px),
            float(loss_px),
            float(filled_price),
            3)

    def place_losswin_loss_order(self, instr, volume, filled_price, loss_px):
        td_console_place_losswin_order(
            self._as_parameter_,
            str.encode(instr),
            int(volume),
            0, 
            0,
            float(loss_px),
            float(filled_price),
            4)

    def cancel_order(self, id = 0, sysid = ''):
        td_console_cancel_order(
                self._as_parameter_,
                int(id),
                str.encode(sysid))

    def flat_order(self):
        td_console_flat_order(self._as_parameter_)

    def change_position(self, contract1, volume1, contract2, volume2):
        td_console_change_position(
            self._as_parameter_,
            str.encode(contract1),
            int(volume1),
            str.encode(contract2),
            int(volume2))

    LOSSWIN = 0
    ORDERHANDLE = 1

    def add_contract(self, contract, tag, kind=LOSSWIN):
        td_console_add_contract(
            self._as_parameter_,
            contract,
            tag,
            int(kind))

    def query_commission(self, instr):
        td_console_query_order(self._as_parameter_,
            str.encode(instr), self.QUERY_ORDER_COMMISS)

    def query_depth(self):
        td_console_query_order(self._as_parameter_,
            "", self.QUERY_ORDER_DEPTH)

    def query_instrument(self):
        td_console_query_order(self._as_parameter_,
            "", self.QUERY_ORDER_INSTR)

    def query_position(self):
        td_console_query_order(self._as_parameter_,"", self.QUERY_ORDER_POSITION)

class PricerX(Pricer):
    """回调式 pricer：不经 Ts，PLC_ORD 直接发到 Td，ORD_STS 走 self._recv。

    平仓请用 place_order 传 CLOSE / CLOSE_TODAY / CLOSE_YESTERDAY 方向
    （direction 默认 5 = NONE，此时按 is_open 决定 OPEN / CLOSE_TODAY）。
    """
    QUERY_ORDER_DEPTH =  0
    QUERY_ORDER_INSTR = 1
    QUERY_ORDER_COMMISS = 2
    QUERY_ORDER_POSITION = 3
    QUERY_ORDER_PLACEORDER = 4 #(wei tuo cha xun)
    QUERY_ORDER_CUSTOMERCAPITAL = 5 #(ke hu zi jin)

    def __init__(self, md, td):
        if not isinstance(md, Market) and not isinstance(md, SimMd) or not isinstance(td, Market):
            raise ArgumentError()
        CBTYPE = CFUNCTYPE(None, c_uint32, c_void_p, c_size_t)
        new_cb_pricer = c_mod.new_cb_pricer
        new_cb_pricer.restype = c_void_p
        new_cb_pricer.argtypes = [c_void_p, c_void_p, CBTYPE]
        self.cb = CBTYPE(self._recv)
        self._as_parameter_ = new_cb_pricer(md, td, self.cb)

    def __del__(self):
        del_cb_pricer = c_mod.del_cb_pricer
        del_cb_pricer.restype = None
        del_cb_pricer.argtypes = [c_void_p]
        del_cb_pricer(self._as_parameter_)

    def place_order(self, contract, price, volume, is_open, is_ioc, is_etf, logical_id = 0, direction = 5):
        cb_place_order = c_mod.cb_place_order
        cb_place_order.restype = None
        cb_place_order.argtypes = [c_void_p, c_char_p, c_double, c_int64, c_bool, c_bool, c_bool, c_int, c_int]
        cb_place_order(
            self._as_parameter_,
            str.encode(contract.strip()),
            float(price),
            int(volume),
            bool(is_open),
            bool(is_ioc),
            bool(is_etf),
            int(logical_id),
            int(direction))

    def batch_place_order(self, n, contract_list, price_list, volume_list, is_open_list, is_ioc_list, is_etf_list, logical_id_list=[]):
        cb_batch_place_order = c_mod.cb_batch_place_order
        cb_batch_place_order.restype = None
        cb_batch_place_order.argtypes = [c_void_p, c_int, POINTER(c_char_p), POINTER(c_double), POINTER(c_int64), POINTER(c_bool), POINTER(c_bool), POINTER(c_bool), POINTER(c_int32)]
        cb_batch_place_order(
            self._as_parameter_,
            n,
            (c_char_p*n)(*contract_list),
            (c_double*n)(*price_list),
            (c_int64*n)(*volume_list),
            (c_bool*n)(*is_open_list),
            (c_bool*n)(*is_ioc_list),
            (c_bool*n)(*is_etf_list),
            (c_int32*n)(*logical_id_list))

    def cancel_order(self, local_id, exchange_id=''):
        cb_cancel_order = c_mod.cb_cancel_order
        cb_cancel_order.restype = None
        cb_cancel_order.argtypes = [c_void_p, c_uint64, c_char_p]
        cb_cancel_order(
            self._as_parameter_,
            local_id,
            str.encode(exchange_id.strip()))

    def query_commission(self, instr):
        cb_query_order(
            self._as_parameter_,
            str.encode(instr),
            self.QUERY_ORDER_COMMISS)

    def query_depth(self):
        cb_query_order(
            self._as_parameter_,
            "",
            self.QUERY_ORDER_DEPTH)

    def query_instrument(self):
        cb_query_order(
            self._as_parameter_,
            "",
            self.QUERY_ORDER_INSTR)

    def query_position(self):
        cb_query_order(
            self._as_parameter_,"", self.QUERY_ORDER_POSITION)

    def query_placeorder(self):
        cb_query_order(
            self._as_parameter_,"", self.QUERY_ORDER_PLACEORDER)

    def query_customercapital(self):
        cb_query_order(
            self._as_parameter_,"", self.QUERY_ORDER_CUSTOMERCAPITAL)

    def subscribe(self, contract, data_type = 1):
        cb_subscribe = c_mod.cb_subscribe
        cb_subscribe.restype = None
        cb_subscribe.argtypes = [c_void_p, c_char_p]
        cb_subscribe(self._as_parameter_, str.encode(contract.strip()), data_type)

    def unsubscribe(self):
        cb_unsubscribe = c_mod.cb_unsubscribe
        cb_unsubscribe.restype = None
        cb_unsubscribe.argtypes = [c_void_p]
        cb_unsubscribe(self._as_parameter_)

    # currency_kind: RMB, USD, HKD
    def money_transfer(self, currency_kind, amount, is_trans_in, account = "811000000981"):
        cb_money_transfer = c_mod.cb_money_transfer
        cb_money_transfer.restype = None
        cb_money_transfer.argtypes = [c_void_p, c_char_p, c_char_p, c_double, c_bool]
        cb_money_transfer(self._as_parameter_, currency_kind, account, amount, is_trans_in)

    def _recv(self, type, buf, size):
        pbuf = ''.join((c_char * size).from_address(buf))
        if type == 0x1:
            response = subscription_result_t()
        elif type == 0x2:
            response = market_data_t()
        elif type == 0x4:
            response = unsubscription_result_t()
        elif type == 0x1003:
            response = order_result_t()
        elif type == 0x1005:
            response = query_depth_result()
        elif type == 0x1006:
            response = query_position_t()
        elif type == 0x1007:
            response = query_instrument_result()
        elif type == 0x1008:
            response = query_commission_result()
        elif type == 0x1009:
            response = query_placeorder_t()
        elif type == 0x1010:
            response = query_customercapital_t()
        elif type == 0x1012:
            response = td_session_t()
        else:
            return

        response.ParseFromString(pbuf)
        if query_result_failed(response):
            log.warn("query failed (succeed=false): %s" % response.__class__.__name__)
        self.recv(response)

    def recv(self, response):
        # Override; check query_result_failed() before using query_position_t / query_customercapital_t info.
        # td_session_t: 柜台连接状态变化（见模块说明）
        pass

class TickDumper(Pricer):
    def __init__(self, md, db, instr, level):
        if not (isinstance(md, Market) or isinstance(md, SimMd)) or not isinstance(db, FileSysDb):
            raise ArgumentError()
        self._as_parameter_ = new_tick_dumper(
                md,
                db,
                str.encode(instr.strip()),
                level)

class QueryDumper(Pricer):
    QUERY_ORDER_DEPTH =  0
    QUERY_ORDER_INSTR = 1
    QUERY_ORDER_COMMISS = 2
    QUERY_ORDER_POSITION = 3

    def __init__(self, td, db, filename):
        if not isinstance(td,Market) or type(db) is not FileSysDb:
            raise ArgumentError()
        self._as_parameter_ = new_query_dumper(
            td,
            db,
            filename)

    def query_commission(self, instr):
        query_dumper_query(self._as_parameter_, self.QUERY_ORDER_COMMISS, str.encode(instr))

    def query_depth(self):
        query_dumper_query(self._as_parameter_, self.QUERY_ORDER_DEPTH, "")

    def query_instrument(self):
        query_dumper_query(self._as_parameter_, self.QUERY_ORDER_INSTR, "")

    def query_position(self):
        query_dumper_query(self._as_parameter_, self.QUERY_ORDER_POSITION, "")

class CondTrader(Pricer):
    """条件单：行情满足 price_cond 时以 trade_price 报一笔 IOC 单。

    td 必须是 Ts（trade server）句柄，直连 Td 会被拒绝。
    trade_price: 数字为固定价；'U' 涨停 / 'L' 跌停；'S' 或空按买卖方向取涨停 / 跌停。
    mode: 首字母 B/S 买卖；后缀 I 立即触发，O/C/T/Y 指定开仓 / 平仓 / 平今 / 平昨。
    """
    WAITING = 0
    SENT = 1
    WORKING = 2
    FILLED = 3
    PARTIAL_DONE = 4
    CANCELED = 5
    REJECTED = 6
    FAILED = 7

    STATUS_NAMES = ('WAITING', 'SENT', 'WORKING', 'FILLED', 'PARTIAL_DONE', 'CANCELED', 'REJECTED', 'FAILED')

    def __init__(self, md, td, instr, price_cond, volume, trade_price='', mode=''):
        if not isinstance(md, Market) or not isinstance(td, Market):
            raise ArgumentError()
        handle = new_cond_trader(
            md,
            td,
            str.encode(instr.strip()),
            str.encode(price_cond.strip()),
            int(volume),
            str.encode(trade_price.strip()),
            str.encode(mode.strip()))
        if not handle:
            raise ValueError('CondTrader create failed for %s: td must be a trade server (Ts) and volume > 0' % instr)
        self._as_parameter_ = handle

    def status(self):
        return cond_trader_status(self._as_parameter_)

    def status_name(self):
        s = self.status()
        return self.STATUS_NAMES[s] if 0 <= s < len(self.STATUS_NAMES) else 'UNKNOWN'

    def filled(self):
        return cond_trader_filled(self._as_parameter_)

    def done(self):
        return self.status() >= self.FILLED

