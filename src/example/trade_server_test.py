import sys
import os
import time

sys.path.insert(0, "/shared/Dev/ploutus/ploutus/build/debug")
#sys.path.append(sys.argv[1] if len(sys.argv) > 1 else "build/debug")
from ploutus import *

log.reset('', log.VERBOSE)

datafile = ["/shared/database/shfe_day_replay/shfe_day_20161130"]

#conf.add("signal", "/shared/config/vars.conf")
conf.add("signal", "/shared/config/signals.conf")
conf.add("symbol", "/shared/config/symbol_list.conf")
#conf.add("strategy", "/shared/config/strategy.conf")
#conf.add("strategy", "/shared/config/strategy_info")
conf.add("strategy", "/shared/config/strategy_info.conf")

sim_td = mkt.TdRander(pass_rate=1);
sim_md = mkt.MdReplayer(datafile);

#internet_td = mkt.Td(
#        ip="tcp://58.246.96.150:20711",
#        broker="0129",
#        user="012983021062",
#        password="123456",
#        location="SHFE",
#        type=mkt.Td.USTP);

#internet_md = mkt.Md(
#        ip="tcp://58.246.96.150:20712",
#        broker="0129",
#        user="012983021062",
#        password="123456",
#        type=mkt.Md.USTP);

ts = mkt.Ts(sim_td)
ss = mkt.Ss(sim_md)
strat = prc.Strategy(ts, ss)

strat.init("rb.1")

#rb_strat = prc.Strategy(ts, ss, "rb.1")

strat.start()
#sim_md.run(10000000)

#while True:
#    time.sleep(60)
