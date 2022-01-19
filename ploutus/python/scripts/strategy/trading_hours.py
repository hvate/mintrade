'''
2018 Ping Xu
All rights reserved.
'''

from ploutus import *
import datetime
import pandas as pd

sec_to_nano = 1000000000

def nano_in_day(nano):
    return nano % (24*60*60*sec_to_nano)

def str2nano(s):
    # HH:MM
    if len(s)==5:
        hours = int(s[0:2])
        mins = int(s[3:])
        secs = 0
    # HH:MM:SS
    elif len(s)==8:
        hours = int(s[0:2])
        mins = int(s[3:5])
        secs = int(s[6:])
    return ((hours*60+mins)*60+secs)*sec_to_nano

def nano2str(nano):
    dt = datetime.datetime.fromtimestamp(nano // 1000000000) - pd.to_timedelta('8h')
    s = dt.strftime('%H:%M:%S.%f')[:-3]
    return s
    
class ClockRange(object):
    # range: "09:00-15:00"
    def __init__(self, range):
        if len(range)==11:
            self.stime = str2nano(range[0:5])
            self.etime = str2nano(range[6:11])
        elif len(range)==17:
            self.stime = str2nano(range[0:8])
            self.etime = str2nano(range[9:18])
                
        if (self.stime > self.etime):
            log.erro("[clock_range] stime " + nano2str(self.stime) + " is after etime " + nano2str(self.etime))

    def __str__(self):
        return nano2str(self.stime) + "-" + nano2str(self.etime)
        
    def is_within(self, t):
        return (nano_in_day(t)>=self.stime and nano_in_day(t)<=self.etime)

    def is_after(self, t):
        return (nano_in_day(t)>self.etime)

    def is_before(self, t):
        return (nano_in_day(t)<self.stime)

    def set_range(self, stime, etime):
        self.stime = stime
        self.etime = etime
        if (self.stime > self.etime):
            log.erro("[clock_range] stime " + nano2str(self.stime) + " is after etime " + nano2str(self.etime))
    
        
class Tradinghours(object):
    def __init__(self, sessions, stime, etime):
        self.stime = str2nano(stime)
        self.etime = str2nano(etime)
        self.sessions = []
        for range in sessions:
            self.sessions.append(ClockRange(range))

        self.flat_seconds = None
        self.flat_times = None

    def set_flat_time(self, flat_times, flat_seconds):
        self.flat_seconds = flat_seconds;
        self.flat_times = []
        for f in flat_times:
            self.flat_times.append(str2nano(f))

    def in_trading_hour(self, t):
        for s in self.sessions:
            if s.is_within(t):
                return True
        return False


    def in_force_close(self, t):
        if self.flat_times is not None:
            for f in self.flat_times:
                if nano_in_day(t) >= f-self.flat_seconds*sec_to_nano \
                   and nano_in_day(t) <= f:
                    return True
        return False
    
        
    def __str__(self):
        s = []
        for r in self.sessions:
            if len(s)==0:
                s = str(r)
            else:
                s = s + " " + str(r)

        if self.flat_times is not None:
            flat = "flat_times"
            for f in self.flat_times:
                flat = flat + " " + nano2str(f)
        else:
            flat = ""
                
                
        return "[trading_hours] stime " + nano2str(self.stime) + \
            " etime " + nano2str(self.etime) + \
            " clock_range " + s + \
            " flat_seconds " + str(self.flat_seconds) + \
            " " + flat
    
