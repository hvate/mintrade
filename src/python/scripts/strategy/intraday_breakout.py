'''
2026 Hvate
All rights reserved.
'''

import numpy as np
from ploutus import log, order_handler
from strategy import Strategy, TradingStat, TimeStat, MarketStat
from trading_hours import nano2str, nano_in_day, str2nano

class IntradayBreakout(Strategy):
    def __init__(self, md, ss, ts, strat_name, config):
        self.order_handler = order_handler.LosswinHandler(strat_name, ts, ss)
        super(IntradayBreakout, self).__init__(md, ss, ts, strat_name, config)
        self.log = "[" + strat_name + "] ";
        self.param_ready = self.on_setup()
        self.market_listener.subscribe(str(self.config.symbol.contract))

    def on_ack_market(self, ack):
        super(IntradayBreakout, self).on_ack_market(ack)
        super(IntradayBreakout, self).start()

    def is_stop(self, md_time):
        if self.trading_status == TradingStat.STOPPED:
            return True
        if self.time_status == TimeStat.TRADING_HOUR and nano_in_day(md_time) > self.flat_time:
            return True
        if self.time_status == TimeStat.CLOSE_TIME:
            return True
        return False

    def is_skip(self):
        if self.time_status != TimeStat.TRADING_HOUR \
           or self.mkt_status != MarketStat.NORMAL \
           or self.done \
           or self.stage >= 5:
            return True
        return False
                                
    def on_pub_market(self, market_data):
        super(IntradayBreakout, self).on_pub_market(market_data)

        md_time = market_data.timestamps.exchange
        if self.is_stop(md_time):
            self.market_listener.unsubscribe()
            self.order_handler.terminate(1)
            super(IntradayBreakout, self).stop()
            return
                                                                                                                                    
        if self.is_skip():
            log.verbose(self.log+" skip trade logic " + str(self.time_status) + " " + str(self.mkt_status))
            return

        if self.open_volume == 0 and nano_in_day(md_time) > self.open_volume_time:
            self.open_volume = market_data.volume
            log.warn(self.log + " contract " + market_data.contract + \
                     " timestamp " + nano2str(md_time) + \
                     " initialize open_volume " + str(self.open_volume))
            return

        if nano_in_day(md_time) <= self.base_volume_time:
            self.base_volume = market_data.volume - self.open_volume
            return
        elif not self.base_volume_done:
            log.warn(self.log + " contract " + market_data.contract + \
                     " timestamp " + nano2str(md_time) + \
                     " base_volume " + str(self.base_volume))
            self.base_volume_done = True
            return

        # finish initializing base_volume
        checkpoint = False
        if nano_in_day(md_time) >= self.checkpoints[self.stage] \
           and not self.done:
            self.stage += 1
            checkpoint = True

        if self.stage == 0 or self.stage > 5 or self.done:
            return

        if not checkpoint:
            self.px_close = market_data.lastprice
            if np.isnan(self.px_high):
                self.px_high = market_data.lastprice
            else:
                self.px_high = max(self.px_high, market_data.lastprice)
            if np.isnan(self.px_low):
                self.px_low = min(self.px_low, market_data.lastprice)
            else:
                self.px_low = market_data.lastprice
            self.end_volume = market_data.volume
            return

        #checkpoint logic
        if nano_in_day(md_time) == self.checkpoints[self.stage - 1]:
            self.end_volume = market_data.volume
            self.px_close = market_data.lastprice
            self.px_low = min(self.px_low, market_data.lastprice)
            self.px_high = max(self.px_high, market_data.lastprice)

        log.warn(self.log + " contract " + market_data.contract + \
                 " timestamp " + nano2str(md_time) + \
                 " ohlc " + str(self.px_open) + " " + \
                 str(self.px_high) + " " + \
                 str(self.px_low) + " " + \
                 str(self.px_close) + " " + \
                 "period_volume " + str(self.end_volume-self.start_volume) + \
                 " base_volume " + str(self.base_volume) + \
                 " thresh " + str(self.volume_thresh[self.stage-1]))
        
        #open logic
        if self.stage > 1 and \
           self.end_volume - self.start_volume > self.volume_thresh[self.stage -1] * self.base_volume and \
           self.px_close != self.px_open:
            bid = market_data.bid[0].price
            ask = market_data.ask[0].price
            bid_qty = market_data.bid[0].volume
            ask_qty = market_data.ask[0].volume
            log.warn(self.log + " contract " + market_data.contract + \
                     " timestamp " + nano2str(md_time) + \
                     " current_volume " + str(self.end_volume) + \
                     " start_volume " + str(self.start_volume) + \
                     " base_volume " + str(self.base_volume) + \
                     " thresh " + str(self.volume_thresh[self.stage-1]))

            target_qty = 0
            signal = " FLAT SIGNAL"
            if self.px_close > self.px_open:
                target_qty = 1
                signal = " LONG SIGNAL"
                target_px = bid
                profit_px = market_data.max_price
            elif self.px_close < self.px_open:
                target_qty = -1
                signal = " SHORT SIGNAL"
                target_px = ask
                profit_px = market_data.min_price
                                                        
            log.warn(self.log + " contract " + market_data.contract + \
                     " timestamp " + nano2str(md_time) + \
                     " bid " + str(bid_qty) + "@" + str(bid) + \
                     " ask " + str(ask_qty) + "@" + str(ask) + \
                     str(signal))
                                                                                                                                                                                
            if target_qty!=0:
                self.done = True
                for stop in self.stops_sizes:
                    size = target_qty * self.stops_sizes[stop]
                    loss_px = target_px - target_qty * int(stop) * self.config.symbol.ticksize
                    self.order_handler.place_losswin_order(md_time, size, target_px, profit_px, loss_px)

        #initialize for next checkpoint
        self.px_low = market_data.lastprice
        self.px_open = market_data.lastprice
        self.px_high = market_data.lastprice
        self.end_volume = market_data.volume
        self.px_close = market_data.lastprice
        self.start_volume = market_data.volume
        log.warn(self.log + " " + nano2str(md_time) + " initialize checkpoint " \
                 + str(self.px_open) + " " + str(self.end_volume))

    def on_setup(self):
        d = self.config.d
        self.stage = 0
        self.open_volume = 0
        self.base_volume = 0
        self.start_volume = 0
        self.end_volume = 0
        self.base_volume_done = False
        self.px_open = np.nan
        self.px_high = np.nan
        self.px_low = np.nan
        self.px_close = np.nan
        self.done = False
            
        if d.has_key('stops_sizes'):
            self.stops_sizes = d['stops_sizes']
        else:
            log.erro(self.log + " cannot find param stops_sizes")
            return False
        
        self.checkpoints = []
        self.volume_thresh = []
        if d.has_key('checkpoints') and \
           d.has_key('volume_thresholds'):
            for c in d['checkpoints']:
                self.checkpoints.append(str2nano(str(c)))
                self.volume_thresh.append(d['volume_thresholds'][str(c)])
        else:
            log.erro(self.log+" cannot find param checkpoints/volume_thresholds")
            return False
            
        if d.has_key('open_volume_time') and \
           d.has_key('base_volume_time') and \
           d.has_key('flat_time'):
            self.open_volume_time = str2nano(d['open_volume_time'])
            self.base_volume_time = str2nano(d['base_volume_time'])
            self.flat_time = str2nano(d['flat_time'])
        else:
            log.erro(self.log+" cannot find param open_volume_time/base_volume_time/flat_time")
            return False
        return True
        
