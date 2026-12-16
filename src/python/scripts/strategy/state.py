'''
2026 Hvate
All rights reserved.
'''

from ploutus import log, prc
from config import Config

class State(object):
    def __init__(self, config):
        self.trading_hours = ''
        self.ready = False

class Factory(object):
    @staticmethod
    def make(env, strategy, md, td):
        config = Config.from_name(strategy, env)
        s = Strategy(md, td, config)
        if (config.pricer_type == "INTRADAY_VOLUME"):
            log.warn("INTRADAY_VOLUME")
        else:
            log.erro("Unknonw pricer type "+config.pricer_type)

        return s

class Strategy(prc.PricerX):
    def __init__(self, md, td, config):
        prc.PricerX.__init__(self, md, td)
        self.config = config
        return

    def on_setup():
        return

    def on_ack_market():
        return

    def on_pub_market():
        return

    def start():
        return

class Intraday_volume(Strategy):
    def __init__(self):
        return
