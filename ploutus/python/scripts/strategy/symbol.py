'''                                                                                                                                                                                                               2018 Ping Xu                                                                                                                                                                                                      All rights reserved.                                                                                                                                                                                              '''
import sys
import json
from ploutus import *
from env import *

class Symbol(object):
    def __init__(self, symbol, d):
        self.symbol = symbol
        self.contract = d['contract']
        self.ticksize = d['ticksize']
        self.multiplier = d['multiplier']
        self.commission = d['commission']
        self.mode = d['mode']
        self.exchange = d['exchange']
        self.d = d

    def __str__(self):
        return "[symbol] symbol " + self.symbol + \
            " contract " + self.contract + \
            " ticksize " + str(self.ticksize) + \
            " multiplier " + str(self.multiplier) + \
            " commission " + str(self.commission) + \
            " mode " + self.mode + \
            " exchange " + self.exchange
    
    @staticmethod
    def from_name(symbol, env):
        fp = file(env.symbol_conf, 'r')
        d = json.loads(fp.read())
        if symbol in d:
            return Symbol(symbol, d[symbol])
        else:
            log.erro("Unknown symbol name "+symbol)

        
