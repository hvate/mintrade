'''
2026 Hvate
All rights reserved.
'''

import os
import sys
from .c_mod import c_mod
from ctypes import *
from . import log
from .mkt import Market
from .simulator import SimTd
from .simulator import SimMd

class Position(object):
    def __init__(self,
                 realized_pnl,
                 unrealized_pnl,
                 position,
                 volume,
                 commission):
        self.realized_pnl = realized_pnl
        self.unrealized_pnl = unrealized_pnl
        self.position = position
        self.volume = volume
        self.commission = commission

    def __str__(self):
        return "[realized_pnl] " + str(self.realized_pnl) \
            + " [unrealized_pnl] " + str(self.unrealized_pnl) \
            + " [position] " + str(self.position) \
            + " [volume] " + str(self.volume) \
            + " [commission] " + str(self.commission) \
        
class OrderHandler(object):
    IOC = 1
    GFD = 2
    def __del__(self):
        del_order_handler = c_mod.del_order_handler
        del_order_handler.restype = None
        del_order_handler.argtypes = [c_void_p]
        del_order_handler(self._as_parameter_)

    def __init__(self, strategy, ts, ss):
        new_order_handler = c_mod.new_order_handler
        new_order_handler.restype = c_void_p
        new_order_handler.argtypes = [c_char_p, c_void_p, c_void_p]
        self._as_parameter_ = new_order_handler(strategy, ts, ss)

    def set_chain(self, receptor):
        order_handler_set_chain = c_mod.order_handler_set_chain
        order_handler_set_chain.restype = None
        order_handler_set_chain.argtypes = [c_void_p, c_void_p]
        order_handler_set_chain(self._as_parameter_, receptor)
        
    def subscribe(self):
        order_handler_subscribe = c_mod.order_handler_subscribe
        order_handler_subscribe.restype = None
        order_handler_subscribe.argtypes = [c_void_p]
        order_handler_subscribe(self._as_parameter_)

    def unsubscribe(self):
        order_handler_unsubscribe = c_mod.order_handler_unsubscribe
        order_handler_unsubscribe.restype = None
        order_handler_unsubscribe.argtypes = [c_void_p]
        order_handler_unsubscribe(self._as_parameter_)
                                                                                                            
    def place_order(self, timestamp, volume, price, time_cond):
        order_handler_place_order = c_mod.order_handler_place_order
        order_handler_place_order.restype = None
        order_handler_place_order.argtypes = [c_void_p, c_uint64, c_int64, c_double, c_int64]
        order_handler_place_order(
            self._as_parameter_,
            int(timestamp),
            int(volume),
            float(price),
            int(time_cond))

    def cancel_order(self, local_id):
        order_handler_cancel_order = c_mod.order_handler_cancel_order
        order_handler_cancel_order.restype = None
        order_handler_cancel_order.argtypes = [c_void_p, c_uint64]
        order_handler_cancel_order(
            self._as_parameter_,
            int(local_id))

    def get_position(self):
        order_handler_get_realized_pnl = c_mod.order_handler_get_realized_pnl
        order_handler_get_realized_pnl.restype = c_double
        order_handler_get_realized_pnl.argtypes = [c_void_p]

        order_handler_get_unrealized_pnl = c_mod.order_handler_get_unrealized_pnl
        order_handler_get_unrealized_pnl.restype = c_double
        order_handler_get_unrealized_pnl.argtypes = [c_void_p]

        order_handler_get_position = c_mod.order_handler_get_position
        order_handler_get_position.restype = c_int64
        order_handler_get_position.argtypes = [c_void_p]
                        
        order_handler_get_volume = c_mod.order_handler_get_volume
        order_handler_get_volume.restype = c_int64
        order_handler_get_volume.argtypes = [c_void_p]

        order_handler_get_commission = c_mod.order_handler_get_commission
        order_handler_get_commission.restype = c_double
        order_handler_get_commission.argtypes = [c_void_p]

        realized = order_handler_get_realized_pnl(self._as_parameter_)
        unrealized = order_handler_get_unrealized_pnl(self._as_parameter_)
        position = order_handler_get_position(self._as_parameter_)
        volume = order_handler_get_volume(self._as_parameter_)
        commission = order_handler_get_commission(self._as_parameter_)
        return Position(realized, unrealized, position, volume, commission)
        
class LosswinHandler(object):
    def __del__(self):
        del_losswin_handler = c_mod.del_losswin_handler
        del_losswin_handler.restype = None
        del_losswin_handler.argtypes = [c_void_p]
        del_losswin_handler(self._as_parameter_)
                                        
    def __init__(self, strategy, ts, ss):
        new_losswin_handler = c_mod.new_losswin_handler
        new_losswin_handler.restype = c_void_p
        new_losswin_handler.argtypes = [c_char_p, c_void_p, c_void_p]
        self._as_parameter_ = new_losswin_handler(strategy, ts, ss)

    def set_chain(self, receptor):
        losswin_handler_set_chain = c_mod.losswin_handler_set_chain
        losswin_handler_set_chain.restype = None
        losswin_handler_set_chain.argtypes = [c_void_p, c_void_p]
        losswin_handler_set_chain(self._as_parameter_, receptor)
                        
    def subscribe(self):
        losswin_handler_subscribe = c_mod.losswin_handler_subscribe
        losswin_handler_subscribe.restype = None
        losswin_handler_subscribe.argtypes = [c_void_p]
        losswin_handler_subscribe(self._as_parameter_)

    def unsubscribe(self):
        losswin_handler_unsubscribe = c_mod.losswin_handler_unsubscribe
        losswin_handler_unsubscribe.restype = None
        losswin_handler_unsubscribe.argtypes = [c_void_p]
        losswin_handler_unsubscribe(self._as_parameter_)

    def place_losswin_order(self, timestamp, volume, target_px, profit_px, loss_px):
        losswin_handler_place_losswin_order = c_mod.losswin_handler_place_losswin_order
        losswin_handler_place_losswin_order.restype = c_uint64
        losswin_handler_place_losswin_order.argtypes = [c_void_p, c_uint64, c_int64, c_double, c_double, c_double]
        return losswin_handler_place_losswin_order(
            self._as_parameter_,
            int(timestamp),
            int(volume),
            float(target_px),
            float(profit_px),
            float(loss_px))

    def terminate(self, count):
        losswin_handler_terminate = c_mod.losswin_handler_terminate
        losswin_handler_terminate.restype = None
        losswin_handler_terminate.argtypes = [c_void_p, c_uint64]
        losswin_handler_terminate(
            self._as_parameter_,
            int(count))
        
    def get_position(self):
        losswin_handler_get_realized_pnl = c_mod.losswin_handler_get_realized_pnl
        losswin_handler_get_realized_pnl.restype = c_double
        losswin_handler_get_realized_pnl.argtypes = [c_void_p]

        losswin_handler_get_unrealized_pnl = c_mod.losswin_handler_get_unrealized_pnl
        losswin_handler_get_unrealized_pnl.restype = c_double
        losswin_handler_get_unrealized_pnl.argtypes = [c_void_p]
        
        losswin_handler_get_position = c_mod.losswin_handler_get_position
        losswin_handler_get_position.restype = c_int64
        losswin_handler_get_position.argtypes = [c_void_p]

        losswin_handler_get_volume = c_mod.losswin_handler_get_volume
        losswin_handler_get_volume.restype = c_int64
        losswin_handler_get_volume.argtypes = [c_void_p]

        losswin_handler_get_commission = c_mod.losswin_handler_get_commission
        losswin_handler_get_commission.restype = c_double
        losswin_handler_get_commission.argtypes = [c_void_p]

        realized = losswin_handler_get_realized_pnl(self._as_parameter_)
        unrealized = losswin_handler_get_unrealized_pnl(self._as_parameter_)
        position = losswin_handler_get_position(self._as_parameter_)
        volume = losswin_handler_get_volume(self._as_parameter_)
        commission = losswin_handler_get_commission(self._as_parameter_)
        return Position(realized, unrealized, position, volume, commission)
                                                                                                                                                            
