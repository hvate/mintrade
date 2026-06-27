#!/usr/bin/env python2
# -*- coding: utf-8 -*-
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ploutus_env
ploutus_env.setup()
from ploutus import conf, mkt, prc, log

log.reset('', log.VERBOSE)

STRATEGY_NAME = "rb.test"
TRADING_DAY = "20161130"

datafile = [ploutus_env.replay_file()]

conf.add("risk",     ploutus_env.config_path("risk.conf"))
conf.add("signal",   ploutus_env.config_path("signals.conf"))
conf.add("symbol",   ploutus_env.config_path("symbol_list.conf"))
conf.add("strategy", ploutus_env.config_path("strategy.conf"))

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
strat = prc.Strategy(STRATEGY_NAME, TRADING_DAY, ts, ss)

strat.start()
sim_md.run(10000000)

#while True:
#    time.sleep(60)
