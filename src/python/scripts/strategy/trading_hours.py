'''
2026 Hvate
All rights reserved.
'''

import datetime
import pandas as pd
from ploutus import log

sec_to_nano = 1000000000
nano_at_6am = 6 * 60 * 60 * sec_to_nano
nano_per_day = 24 * 60 * 60 * sec_to_nano

def nano_in_day(nano):
    nanos_ = nano % nano_per_day
    return nanos_ if nanos_ > nano_at_6am else nanos_ + nano_per_day

def str2nano(s):
    if not s:
        return 0
    # HH:MM
    if len(s) == 5:
        hours = int(s[0:2])
        mins = int(s[3:])
        secs = 0
    # HH:MM:SS
    elif len(s) == 8:
        hours = int(s[0:2])
        mins = int(s[3:5])
        secs = int(s[6:])
    else:
        return 0
    return nano_in_day(((hours * 60 + mins) * 60 + secs) * sec_to_nano)

def nano2str(nano):
    dt = datetime.datetime.fromtimestamp(nano // 1000000000) - pd.to_timedelta('8h')
    s = dt.strftime('%H:%M:%S.%f')[:-3]
    return s
    
def _try_set_clock_range(stime_str, etime_str):
    start_n = str2nano(stime_str)
    end_n = str2nano(etime_str)
    if nano_in_day(start_n) > nano_in_day(end_n):
        log.warn("[clock_range] start {} is after end {}".format(stime_str, etime_str))
        return None, None, False
    return start_n, end_n, True

class ClockRange(object):
    # range: "09:00-15:00"
    def __init__(self, range):
        self.stime = 0
        self.etime = 0
        if len(range) == 11:
            start_n, end_n, ok = _try_set_clock_range(range[0:5], range[6:11])
        elif len(range) == 17:
            start_n, end_n, ok = _try_set_clock_range(range[0:8], range[9:17])
        else:
            return
        if ok:
            self.stime = start_n
            self.etime = end_n

    def __str__(self):
        return nano2str(self.stime) + "-" + nano2str(self.etime)
        
    def is_within(self, t):
        return (nano_in_day(t) >= nano_in_day(self.stime) and nano_in_day(t) <= nano_in_day(self.etime))

    def is_after(self, t):
        return (nano_in_day(t) > nano_in_day(self.etime))

    def is_before(self, t):
        return (nano_in_day(t) < nano_in_day(self.stime))

    def set_range(self, stime, etime):
        start_n, end_n, ok = _try_set_clock_range(stime, etime)
        if not ok:
            return False
        self.stime = start_n
        self.etime = end_n
        return True
    
        
class Tradinghours(object):
    def __init__(self, sessions, stime, etime):
        self.sessions = []
        for range in sessions:
            self.sessions.append(ClockRange(range))

        env_start = nano_in_day(str2nano(stime))
        env_end = nano_in_day(str2nano(etime))
        orig_start, orig_end = env_start, env_end
        for s in self.sessions:
            env_start = min(env_start, nano_in_day(s.stime))
            env_end = max(env_end, nano_in_day(s.etime))
        if env_start != orig_start or env_end != orig_end:
            log.info("[TRADING_HOURS]: expanded envelope from {}-{} to {}-{}".format(
                nano2str(orig_start), nano2str(orig_end),
                nano2str(env_start), nano2str(env_end)))
        self.stime = env_start
        self.etime = env_end

        self.flat_seconds = None
        self.flat_times = None

    def set_flat_time(self, flat_times, flat_seconds):
        self.flat_seconds = flat_seconds;
        self.flat_times = []
        for f in flat_times:
            self.flat_times.append(str2nano(f))

    def in_trading_hour(self, t):
        if not (nano_in_day(t) >= nano_in_day(self.stime) and nano_in_day(t) <= nano_in_day(self.etime)):
            log.warn("[TRADING_HOURS]: timestamp " + nano2str(t) + " is NOT in trading hours")
            return False
        for s in self.sessions:
            if s.is_within(t):
                return True
        return False

    def in_force_close(self, t):
        # Align with C++ trading_hours_t::is_force_close: both bounds use nano_in_day
        # so overnight flat times (e.g. 01:00 -> 25:00) and pre-6AM offsets wrap correctly.
        if self.flat_times is not None:
            flat_nanos = self.flat_seconds * sec_to_nano
            t_day = nano_in_day(t)
            for f in self.flat_times:
                if t_day >= nano_in_day(f - flat_nanos) and t_day <= nano_in_day(f):
                    return True
        return False
    
    def __str__(self):
        s = []
        for r in self.sessions:
            if len(s) == 0:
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
    
