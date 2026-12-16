'''
2026 Hvate
All rights reserved.
'''

from .protobuf.subscription_t_pb2 import *
from .protobuf.market_data_t_pb2 import *
from .protobuf.order_t_pb2 import *
from .protobuf.query_t_pb2 import *

from .c_mod import c_mod
from ctypes import *
from . import log
from .mkt import Market
from .simulator import SimTd
from .simulator import SimMd
from .prc import query_result_failed

cb_trader_query_order = c_mod.cb_trader_query_order
cb_trader_query_order.restype = None
cb_trader_query_order.argtypes = [c_void_p, c_void_p, c_int32]

class Callback(object):
    def __del__(self):
        del_callback = c_mod.del_callback
        del_callback.restype = None
        del_callback.argtypes = [c_void_p]
        del_callback(self._as_parameter_)

class CallbackTrader(Callback):
    # Order Mode enum
    IOC = 1
    GFD = 2
    # Query Mode enum
    QUERY_ORDER_DEPTH =  0
    QUERY_ORDER_INSTR = 1
    QUERY_ORDER_COMMISS = 2
    QUERY_ORDER_POSITION = 3
    QUERY_ORDER_PLACEORDER = 4 #(wei tuo cha xun)
    QUERY_ORDER_CUSTOMERCAPITAL = 5 #(ke hu zi jin)

    def __init__(self, td):
        if not isinstance(td, Market) and not isinstance(td, SimTd):
            raise ArgumentError()

        CBTYPE = CFUNCTYPE(None, c_uint32, c_void_p, c_size_t)
        new_cb_trader = c_mod.new_cb_trader
        new_cb_trader.restype = c_void_p
        new_cb_trader.argtypes = [c_void_p, CBTYPE]
        self.cb = CBTYPE(self._recv)
        self._as_parameter_ = new_cb_trader(td, self.cb)
    
    def __del__(self):
        del_cb_trader = c_mod.del_cb_trader
        del_cb_trader.restype = None
        del_cb_trader.argtypes = [c_void_p]
        del_cb_trader(self._as_parameter_)

    def place_order(self, contract, price, volume, is_open, is_ioc, is_etf, logical_id = 0, direction = 5):
        cb_trader_place_order = c_mod.cb_trader_place_order
        cb_trader_place_order.restype = None
        cb_trader_place_order.argtypes = [c_void_p, c_char_p, c_double, c_int64, c_bool, c_bool, c_bool, c_int64]
        cb_trader_place_order(
            self._as_parameter_,
            str.encode(contract.strip()),
            float(price),
            int(volume),
            bool(is_open),
            bool(is_ioc),
            bool(is_etf),
            int(logical_id),
            int(direction))

    def batch_place_order(self, n, contract_list, price_list, volume_list, is_open_list, is_ioc_list, is_etf_list, logical_id_list = []):
        cb_trader_batch_place_order = c_mod.cb_trader_batch_place_order
        cb_trader_batch_place_order.restype = None
        cb_trader_batch_place_order.argtypes = [c_void_p, c_int, POINTER(c_char_p), POINTER(c_double), POINTER(c_int64), POINTER(c_bool), POINTER(c_bool), POINTER(c_bool), POINTER(c_int32)]
        cb_trader_batch_place_order(
            self._as_parameter_,
            n,
            (c_char_p*n)(*contract_list),
            (c_double*n)(*price_list),
            (c_int64*n)(*volume_list),
            (c_bool*n)(*is_open_list),
            (c_bool*n)(*is_ioc_list),
            (c_bool*n)(*is_etf_list),
            (c_int32*n)(*logical_id_list))

    def cancel_order(self, local_id):
        cb_trader_cancel_order = c_mod.cb_trader_cancel_order
        cb_trader_cancel_order.restype = None
        cb_trader_cancel_order.argtypes = [c_void_p, c_uint64]
        cb_trader_cancel_order(self._as_parameter_, local_id)

    # have to firstly query_placeorder() before use cancel_order_external()
    # since cancel_order_external depends on query order results
    def cancel_order_external(self, exch_id):
        cb_trader_cancel_order_external = c_mod.cb_trader_cancel_order_external
        cb_trader_cancel_order_external.restype = None
        cb_trader_cancel_order_external.argtypes = [c_void_p, c_char_p]
        cb_trader_cancel_order_external(self._as_parameter_, str.encode(exch_id.strip()))

    def query_commission(self, instr):
        cb_trader_query_order(self._as_parameter_, str.encode(instr), self.QUERY_ORDER_COMMISS)

    def query_depth(self):
        cb_trader_query_order(self._as_parameter_, "", self.QUERY_ORDER_DEPTH)

    def query_instrument(self):
        cb_trader_query_order(self._as_parameter_, "", self.QUERY_ORDER_INSTR)

    def query_position(self):
        cb_trader_query_order(self._as_parameter_,"", self.QUERY_ORDER_POSITION)

    def query_placeorder(self):
        cb_trader_query_order(self._as_parameter_,"", self.QUERY_ORDER_PLACEORDER)

    def query_customercapital(self):
        cb_trader_query_order(
            self._as_parameter_,"", self.QUERY_ORDER_CUSTOMERCAPITAL)

    def _recv(self, type, buf, size):
        if type == 0x1003:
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
            print "Unknown type", str(type)
            assert(False)
            return
        pbuf = ''.join((c_char * size).from_address(buf))
        response.ParseFromString(pbuf)
        if query_result_failed(response):
            log.warn("query failed (succeed=false): %s" % response.__class__.__name__)
        self.recv(response)

    def recv(self, response):
        # Override; check query_result_failed() before using query_position_t / query_customercapital_t info.
        # td_session_t: 柜台连接状态变化（断开 / 重新登录），经 Ts 下过单才会收到
        pass
        #{"contract":"IH1907","pos":3,"holding_px":2908.6},
                            
class CallbackMarket(Callback):
    def __init__(self, md):
        if not isinstance(md, Market) and not isinstance(md, SimMd):
            raise ArgumentError()

        CBTYPE = CFUNCTYPE(None, c_uint32, c_void_p, c_size_t)
        new_cb_market = c_mod.new_cb_market
        new_cb_market.restype = c_void_p
        new_cb_market.argtypes = [c_void_p, CBTYPE]
        self.cb = CBTYPE(self._recv)
        self._as_parameter_ = new_cb_market(md, self.cb)

    def __del__(self):
        del_cb_market = c_mod.del_cb_market
        del_cb_market.restype = None
        del_cb_market.argtypes = [c_void_p]
        del_cb_market(self._as_parameter_)

    def subscribe(self, contract, data_type = 1):
        cb_market_subscribe = c_mod.cb_market_subscribe
        cb_market_subscribe.restype = None
        cb_market_subscribe.argtypes = [c_void_p, c_char_p]
        cb_market_subscribe(self._as_parameter_, str.encode(contract.strip()), data_type)
        
    def unsubscribe(self):
        cb_market_unsubscribe = c_mod.cb_market_unsubscribe
        cb_market_unsubscribe.restype = None
        cb_market_unsubscribe.argtypes = [c_void_p]
        cb_market_unsubscribe(self._as_parameter_)
        
    def _recv(self, type, buf, size):
        pbuf = ''.join((c_char * size).from_address(buf))
        if type == 0x1:
            response = subscription_result_t()
        elif type == 0x2:
            response = market_data_t()
        elif type == 0x4:
            response = unsubscription_result_t()
        else:
            assert(False)
            return
        response.ParseFromString(pbuf)
        self.recv(response)

    def recv(self, response):
        pass

