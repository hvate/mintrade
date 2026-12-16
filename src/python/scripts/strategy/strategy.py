'''
2026 Hvate
All rights reserved.
'''

from ploutus import log
from listener import MarketListener, OrderListener
from trading_hours import nano2str

import numpy as np
from enum import Enum

class TradingStat(Enum):
    INIT = 1
    READY = 2
    TRADING = 3
    STOPPED = 4
    
class TimeStat(Enum):
    TRADING_HOUR = 1
    CLOSE_TIME = 2
    AFTER_CLOSE = 3
    
class MarketStat(Enum):
    NORMAL = 1
    HIT_LIMIT = 2
    HARD_ALERT = 3
    SOFT_ALERT = 4
                                
class Strategy(object):
    def __init__(self, md, ss, ts, strat_name, config):
        self.config = config
        self.strat_name = strat_name
        self.market_listener = MarketListener(md, self)
        self.order_listener = OrderListener(ts, self)
        self.order_handler.subscribe()
        self.order_handler.set_chain(self.order_listener)

        self.trading_status = TradingStat.INIT
        self.time_status = TimeStat.AFTER_CLOSE
        self.mkt_status = MarketStat.HIT_LIMIT
        self.param_ready = False
        self.mkt_ready = False
        self.started = False
        return

    def on_setup(self):
        pass
    
    def on_ack_market(self, ack):
        log.info(self.log + "subscribe contract " + ack.name + " successfully" if ack.is_accept else " failed")
        self.mkt_ready = ack.is_accept
        self.update_trading_status()
    
    def on_pub_market(self, market_data):
        self.log_market_data(market_data)
        self.update_time_status(market_data)
        self.update_mkt_status(market_data)
        self.update_trading_status()

    def on_order_sts(self, response):
        pass

    def position(self):
        return self.order_handler.get_position()
        
    def log_market_data(self, market_data):
        log.info(self.log + "[pub_mkt] " + nano2str(market_data.timestamps.exchange) + \
                 " " + str(market_data.bid[0].volume) + "@" + str(market_data.bid[0].price) + \
                 " " + str(market_data.ask[0].volume) + "@"+ str(market_data.ask[0].price));

    def update_trading_status(self):
        old_stat = self.trading_status
        if self.trading_status == TradingStat.INIT:
            if self.param_ready and self.mkt_ready:
                self.trading_status = TradingStat.READY

        if self.trading_status == TradingStat.READY:
            if self.started:
                self.trading_status=TradingStat.TRADING

        if self.trading_status == TradingStat.TRADING:
            if not self.started:
                self.trading_status = TradingStat.STOPPED

        if self.trading_status == TradingStat.STOPPED:
            if self.started:
                self.trading_status = TradingStat.TRADING
                
        if (old_stat != self.trading_status):
            log.warn(self.log + "[update_trading_status] " + str(old_stat) + "->" + str(self.trading_status))
    
    def update_time_status(self, market_data):
        md_time = market_data.timestamps.exchange
        old_stat = self.time_status
        if self.config.trading_hours.in_trading_hour(md_time):
            self.time_status = TimeStat.TRADING_HOUR
            if self.config.trading_hours.in_force_close(md_time):
                self.time_status = TimeStat.CLOSE_TIME
        else:
            self.time_status = TimeStat.AFTER_CLOSE
                
        if (old_stat != self.time_status):
            log.warn(self.log + "[update_time_status] timestamp " + nano2str(md_time) + " " + str(old_stat) + "->" + str(self.time_status))

    def update_mkt_status(self, market_data):
        if self.time_status != TimeStat.TRADING_HOUR:
            return
        old_stat = self.mkt_status
        valid_md = (market_data.bid[0].price > 0 and \
                    market_data.bid[0].volume > 0 and \
                    market_data.ask[0].price > 0 and \
                    market_data.ask[0].volume > 0)
        mid_px = (market_data.bid[0].price + market_data.ask[0].price) / 2
        hard_alert = (mid_px > market_data.max_price - self.config.hard_alert * self.config.symbol.ticksize or \
                      mid_px < market_data.min_price + self.config.hard_alert * self.config.symbol.ticksize)
        soft_alert = (mid_px > market_data.max_price - self.config.soft_alert * self.config.symbol.ticksize or \
                      mid_px < market_data.min_price + self.config.soft_alert * self.config.symbol.ticksize)

        if not valid_md:
            self.mkt_status = MarketStat.HIT_LIMIT
        elif hard_alert:
            self.mkt_status = MarketStat.HARD_ALERT
        elif soft_alert:
            self.mkt_status = MarketStat.SOFT_ALERT
        else:
            self.mkt_status = MarketStat.NORMAL
        if (old_stat != self.mkt_status):
            log.warn(self.log + "[update_mkt_status] " + str(old_stat) + "->" + str(self.mkt_status))
                     
    def start(self):
        self.started = True
        self.update_trading_status()

    def stop(self):
        self.started = False
        self.update_trading_status()

