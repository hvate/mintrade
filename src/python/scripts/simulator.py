'''
2026 Hvate
All rights reserved.
'''

from .c_mod import c_mod
from ctypes import *
from . import log

class SimTd(object):
    def __del__(self):
        del_simtd = c_mod.del_simtd
        del_simtd.restype = None
        del_simtd.argtypes = [c_void_p]
        del_simtd(self._as_parameter_)

    def subscribe(self, symbol):
        simtd_subscribe = c_mod.simtd_subscribe
        simtd_subscribe.restype = None
        simtd_subscribe.argtypes = [c_void_p, c_char_p]
        simtd_subscribe(self._as_parameter_, str.encode(symbol.strip()))

    def unsubscribe(self):
        simtd_unsubscribe = c_mod.simtd_unsubscribe
        simtd_unsubscribe.restype = None
        simtd_unsubscribe.argtypes = [c_void_p]
        simtd_unsubscribe(self._as_parameter_)

    def process(self):
        simtd_process = c_mod.simtd_process
        simtd_process.restype = None
        simtd_process.argtypes = [c_void_p]
        simtd_process(self._as_parameter_)

class SimMd(object):
    def __del__(self):
        del_simmd = c_mod.del_simmd
        del_simmd.restype = None
        del_simmd.argtypes = [c_void_p]
        del_simmd(self._as_parameter_)
                                            
class TdPats(SimTd):
    def __init__(self, md):
        new_td_pats = c_mod.new_td_pats
        new_td_pats.restype = c_void_p
        new_td_pats.argtypes = [c_void_p]
        self._as_parameter_ = new_td_pats(md)
        
class TdMarket(SimTd):
    def __init__(self, md, slippage):
        new_td_market = c_mod.new_td_market
        new_td_market.restype = c_void_p
        new_td_market.argtypes = [c_void_p, c_double]
        self._as_parameter_ = new_td_market(md, float(slippage))

    def reset(self):
        td_market_reset = c_mod.td_market_reset
        td_market_reset.restype = c_bool
        td_market_reset.argtypes = [c_void_p]
        return td_market_reset(self._as_parameter_)
                                        
class MdReplayer(SimMd):
    def __init__(self, files):
        new_md_replayer = c_mod.new_md_replayer
        new_md_replayer.restype = c_void_p
        new_md_replayer.argtypes = [POINTER(c_char_p), c_size_t]

        filenum = len(files)
        cfiles = (c_char_p * filenum)(*[str.encode(path.strip()) for path in files])
        self._as_parameter_ = new_md_replayer(cast(cfiles, POINTER(c_char_p)), filenum)

    def run(self, steps=0):
        md_replayer_run = c_mod.md_replayer_run
        md_replayer_run.restype = c_size_t
        md_replayer_run.argtypes = [c_void_p, c_size_t]
        return md_replayer_run(self._as_parameter_, int(steps))
