'''
2018 Ping Xu
All rights reserved.
'''
from ploutus import *
from config import *
from enum import Enum
from intraday_breakout import *

class Factory(object):
    @staticmethod
    def make(env, strat, md, ss, ts):
        config = Config.from_name(strat, env)
        if (config.pricer_type == "INTRADAY_VOLUME"):
            log.warn(strat + " pricer_type INTRADAY_VOLUME")
            s = IntradayBreakout(md, ss, ts, strat, config)
        else:
            log.erro("Unknonw pricer type "+config.pricer_type)
        return s
                                                                                    
