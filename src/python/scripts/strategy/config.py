'''
Ping Xu
Copyright 2018 YanYun Tech Co., Ltd. 
'''

import sys
import json
from env import *
from symbol import *
from ploutus import *
from trading_hours import *

class Config(object):
    def __init__(self, strategy, d, env):
        self.strategy = strategy
        self.pricer_type = d['pricer_type']
        self.hard_alert = d['hard_alert']
        self.soft_alert = d['soft_alert']
        self.max_loss = d['max_loss']
        self.unrealized_max_loss = d['unrealized_max_loss']
        self.trade_symbol = d['trade_symbol']
        self.symbol = Symbol.from_name(self.trade_symbol, env)
        self.trading_hours = Tradinghours(d['trading_hours'], d['stime'], d['etime'])
        self.trading_hours.set_flat_time(d['force_flat_times'], d['force_flat_seconds'])
        self.d = d

    def __str__(self):
        return "[config] strategy " + self.strategy + \
            " pricer_type " + self.pricer_type + \
            " hard_alert " + str(self.hard_alert) + \
            " soft_alert " + str(self.soft_alert) + \
            " max_loss " + str(self.max_loss) + \
            " unrealized_max_loss " + str(self.unrealized_max_loss) + \
            " trade_symbol " + str(self.trade_symbol)
    
    @staticmethod
    def from_name(strategy, env):
        fp = file(env.strat_conf, 'r')
        d = json.loads(fp.read())
        if strategy in d:
            return Config(strategy, d[strategy], env)
        else:
            log.erro("Unknown strategy name "+strategy)

        
