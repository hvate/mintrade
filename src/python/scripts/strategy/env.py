'''
Ping Xu 2018
All rights reserved.                                                                                                                                                                                              
'''
import sys
import json
from ploutus import *


class Env(object):
    def __init__(self, strat_conf, symbol_conf, risk_conf):
        self.strat_conf = strat_conf
        self.symbol_conf = symbol_conf
        self.risk_conf = risk_conf
        conf.add("risk", risk_conf)
        conf.add("symbol", symbol_conf)
        conf.add("strategy", strat_conf)
        
    def __str__(self):
        return "strat_conf " + self.strat_conf +  \
            " symbol_conf " + self.symbol_conf +  \
            " risk_conf " + self.risk_conf
        
