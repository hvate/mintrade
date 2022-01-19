'''                                                                                                                                                                                                               2018 Ping Xu                                                                                                                                                                                                      All rights reserved.                                                                                                                                                                                              '''
import sys
import json
from ploutus import *

class Config(object):
    def __init__(self, strat_name, d):
        self.strategy = strat_name
        self.pricer_type = d['pricer_type']
        self.hard_alert = d['hard_alert']
        self.soft_alert = d['soft_alert']
        self.max_loss = d['max_loss']
        self.unrealized_max_loss = d['unrealized_max_loss']
        self.trade_symbol = d['trade_symbol']
        
        self.d = d
        
    @staticmethod
    def from_name(strat_conf, strat_name):
        fp = file(strat_conf, 'r')
        d = json.loads(fp.read())
        if strat_name in d:
            return Config(strat_name, d[strat_name])
        else:
            log.erro("Unknown strategy name "+strat_name)

        
