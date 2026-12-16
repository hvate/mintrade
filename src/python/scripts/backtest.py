'''
2026 Hvate
All rights reserved.
'''
from ctypes import *
from .c_mod import c_mod

class DataAnalyzer(object):
    def __del__(self):
        del_data_analyzer = c_mod.del_data_analyzer
        del_data_analyzer.restype = None
        del_data_analyzer.argtypes = [c_void_p]
        del_data_analyzer(self._as_parameter_)

    def __init__(self, inputfile, stime, etime):
        new_data_analyzer = c_mod.new_data_analyzer
        new_data_analyzer.restype = c_void_p
        new_data_analyzer.argtypes = [c_char_p, c_char_p, c_char_p]
        self._as_parameter_ = new_data_analyzer(
            str.encode(inputfile.strip()),
            str.encode(stime.strip()),
            str.encode(etime.strip()))

    def reset(self, inputfile, stime, etime):
        reset_data_analyzer = c_mod.reset_data_analyzer
        reset_data_analyzer.restype = c_bool
        reset_data_analyzer.argtypes = [c_void_p, c_char_p, c_char_p, c_char_p]
        return reset_data_analyzer(
            self._as_parameter_,
            str.encode(inputfile.strip()),
            str.encode(stime.strip()),
            str.encode(etime.strip()))

    def print_stat(self):
        print_stat = c_mod.print_stat
        print_stat.restype = None
        print_stat.argtypes = [c_void_p]
        return print_stat(
            self._as_parameter_)
    
    def get_slippage(self, symbol):
        get_slippage = c_mod.get_slippage
        get_slippage.restype = c_double
        get_slippage.argtypes = [c_void_p, c_char_p]
        return get_slippage(self._as_parameter_, str.encode(symbol.strip()))

    def get_buy_slippage(self, symbol):
        get_buy_slippage = c_mod.get_buy_slippage
        get_buy_slippage.restype = c_double
        get_buy_slippage.argtypes = [c_void_p, c_char_p]
        return get_buy_slippage(self._as_parameter_, str.encode(symbol.strip()))

    def get_sell_slippage(self, symbol):
        get_sell_slippage = c_mod.get_sell_slippage
        get_sell_slippage.restype = c_double
        get_sell_slippage.argtypes = [c_void_p, c_char_p]
        return get_sell_slippage(self._as_parameter_, str.encode(symbol.strip()))
                                    
    def get_delta_mean(self, symbol, length):
        get_delta_mean = c_mod.get_delta_mean
        get_delta_mean.restype = c_double
        get_delta_mean.argtypes = [c_void_p, c_char_p, c_int]
        return get_delta_mean(self._as_parameter_, str.encode(symbol.strip()), length)
        
    def get_delta_std(self, symbol, length):
        get_delta_std = c_mod.get_delta_std
        get_delta_std.restype = c_double
        get_delta_std.argtypes = [c_void_p, c_char_p, c_int]
        return get_delta_std(self._as_parameter_, str.encode(symbol.strip()), length)

class Bridge(object):
    def __del__(self):
        del_bridge = c_mod.del_bridge
        del_bridge.restype = None
        del_bridge.argtypes = [c_void_p]
        del_bridge(self._as_parameter_)

    def get_stat(self):
        bridge_get_pnl = c_mod.bridge_get_pnl
        bridge_get_pnl.restype = c_double
        bridge_get_pnl.argtypes = [c_void_p]

        bridge_get_lastupdate = c_mod.bridge_get_lastupdate
        bridge_get_lastupdate.restype = c_ulong
        bridge_get_lastupdate.argtypes = [c_void_p]

        bridge_get_rejected_order = c_mod.bridge_get_rejected_order
        bridge_get_rejected_order.restype = c_int
        bridge_get_rejected_order.argtypes = [c_void_p]

        bridge_get_filled_order = c_mod.bridge_get_filled_order
        bridge_get_filled_order.restype = c_int
        bridge_get_filled_order.argtypes = [c_void_p]

        bridge_get_filled_qty = c_mod.bridge_get_filled_qty
        bridge_get_filled_qty.restype = c_int
        bridge_get_filled_qty.argtypes = [c_void_p]

        bridge_get_cancel_qty = c_mod.bridge_get_cancel_qty
        bridge_get_cancel_qty.restype = c_int
        bridge_get_cancel_qty.argtypes = [c_void_p]

        return bridge_get_pnl(self._as_parameter_), \
            bridge_get_filled_order(self._as_parameter_), \
            bridge_get_rejected_order(self._as_parameter_), \
            bridge_get_filled_qty(self._as_parameter_), \
            bridge_get_cancel_qty(self._as_parameter_), \
            bridge_get_lastupdate(self._as_parameter_)
    
class BridgeMarketdata(Bridge):
    def __init__(self, inputfile, tradingday, td):
        new_bridge_marketdata = c_mod.new_bridge_marketdata
        new_bridge_marketdata.restype = c_void_p
        new_bridge_marketdata.argtypes = [c_char_p, c_char_p, c_void_p]
        self._as_parameter_ = new_bridge_marketdata( 
            str.encode(inputfile.strip()), 
            str.encode(tradingday.strip()), 
            td)

    def add_strategy(self, strategy):
        bridge_marketdata_add_strategy = c_mod.bridge_marketdata_add_strategy
        bridge_marketdata_add_strategy.restype = None
        bridge_marketdata_add_strategy.argtypes = [c_void_p, c_char_p]
        bridge_marketdata_add_strategy( 
            self._as_parameter_, 
            str.encode(strategy.strip()));

    def run(self):
        bridge_marketdata_run = c_mod.bridge_marketdata_run
        bridge_marketdata_run.restype = c_ulong
        bridge_marketdata_run.argtypes = [c_void_p]
        return bridge_marketdata_run(self._as_parameter_)
        
class RegressionFast(object):
    def __del__(self):
        del_regression_fast = c_mod.del_regression_fast
        del_regression_fast.restype = None
        del_regression_fast.argtypes = [c_void_p]
        del_regression_fast(self._as_parameter_)

    def __init__(self, inputfile, tradingday, td):
        new_regression_fast = c_mod.new_regression_fast
        new_regression_fast.restype = c_void_p
        new_regression_fast.argtypes = [c_char_p, c_char_p, c_void_p]
        self._as_parameter_ = new_regression_fast(
            str.encode(inputfile.strip()),
            str.encode(tradingday.strip()),
            td)
        
    def run(self, strategy, force_break = False):
        regression_fast_run = c_mod.regression_fast_run
        regression_fast_run.restype = c_ulong
        regression_fast_run.argtypes = [c_void_p, c_char_p, c_bool]
        return regression_fast_run(
            self._as_parameter_,
            str.encode(strategy.strip()),
            force_break)

    def get_signal(self):
        regression_fast_get_pos_signal = c_mod.regression_fast_get_pos_signal
        regression_fast_get_pos_signal.restype = c_double
        regression_fast_get_pos_signal.argtypes = [c_void_p]

        regression_fast_get_neg_signal = c_mod.regression_fast_get_neg_signal
        regression_fast_get_neg_signal.restype = c_double
        regression_fast_get_neg_signal.argtypes = [c_void_p]
        
        return regression_fast_get_pos_signal(self._as_parameter_), \
            regression_fast_get_neg_signal(self._as_parameter_)
        
        
    def get_stat(self):
        regression_fast_get_pnl = c_mod.regression_fast_get_pnl
        regression_fast_get_pnl.restype = c_double
        regression_fast_get_pnl.argtypes = [c_void_p]

        regression_fast_get_lastupdate = c_mod.regression_fast_get_lastupdate
        regression_fast_get_lastupdate.restype = c_ulong
        regression_fast_get_lastupdate.argtypes = [c_void_p]
        
        regression_fast_get_rejected_order = c_mod.regression_fast_get_rejected_order
        regression_fast_get_rejected_order.restype = c_int
        regression_fast_get_rejected_order.argtypes = [c_void_p]
        
        regression_fast_get_filled_order = c_mod.regression_fast_get_filled_order
        regression_fast_get_filled_order.restype = c_int
        regression_fast_get_filled_order.argtypes = [c_void_p]
        
        regression_fast_get_filled_qty = c_mod.regression_fast_get_filled_qty
        regression_fast_get_filled_qty.restype = c_int
        regression_fast_get_filled_qty.argtypes = [c_void_p]
        
        regression_fast_get_cancel_qty = c_mod.regression_fast_get_cancel_qty
        regression_fast_get_cancel_qty.restype = c_int
        regression_fast_get_cancel_qty.argtypes = [c_void_p]

        regression_fast_get_slippage = c_mod.regression_fast_get_slippage
        regression_fast_get_slippage.restype = c_double
        regression_fast_get_slippage.argtypes = [c_void_p]
                
        return regression_fast_get_pnl(self._as_parameter_), \
            regression_fast_get_filled_order(self._as_parameter_), \
            regression_fast_get_rejected_order(self._as_parameter_), \
            regression_fast_get_filled_qty(self._as_parameter_), \
            regression_fast_get_cancel_qty(self._as_parameter_), \
            regression_fast_get_lastupdate(self._as_parameter_), \
            regression_fast_get_slippage(self._as_parameter_)
                                                                                                                                        
class Regression(object):
    def __del__(self):
        del_regression = c_mod.del_regression
        del_regression.restype = None
        del_regression.argtypes = [c_void_p]
        del_regression(self._as_parameter_)

    def __init__(self, name, tradingday, td, ss):
        new_regression = c_mod.new_regression
        new_regression.restype = c_void_p
        new_regression.argtypes = [c_char_p, c_char_p, c_void_p, c_void_p]
        self._as_parameter_ = new_regression(
            str.encode(name.strip()),
            str.encode(tradingday.strip()), td, ss)

    def get_stat(self):
        regression_get_pnl = c_mod.regression_get_pnl
        regression_get_pnl.restype = c_double
        regression_get_pnl.argtypes = [c_void_p]

        regression_get_lastupdate = c_mod.regression_get_lastupdate
        regression_get_lastupdate.restype = c_ulong
        regression_get_lastupdate.argtypes = [c_void_p]
                        
        regression_get_rejected_order = c_mod.regression_get_rejected_order
        regression_get_rejected_order.restype = c_int
        regression_get_rejected_order.argtypes = [c_void_p]

        regression_get_filled_order = c_mod.regression_get_filled_order
        regression_get_filled_order.restype = c_int
        regression_get_filled_order.argtypes = [c_void_p]

        regression_get_filled_qty = c_mod.regression_get_filled_qty
        regression_get_filled_qty.restype = c_int
        regression_get_filled_qty.argtypes = [c_void_p]

        regression_get_cancel_qty = c_mod.regression_get_cancel_qty
        regression_get_cancel_qty.restype = c_int
        regression_get_cancel_qty.argtypes = [c_void_p]

        regression_get_slippage = c_mod.regression_get_slippage
        regression_get_slippage.restype = c_double
        regression_get_slippage.argtypes = [c_void_p]
        
        return regression_get_pnl(self._as_parameter_), \
            regression_get_filled_order(self._as_parameter_), \
            regression_get_rejected_order(self._as_parameter_), \
            regression_get_filled_qty(self._as_parameter_), \
            regression_get_cancel_qty(self._as_parameter_), \
            regression_get_lastupdate(self._as_parameter_), \
            regression_get_slippage(self._as_parameter_)
    
