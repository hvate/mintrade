#!/usr/bin/env python2
# -*- coding: utf-8 -*-
import sys
import os

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ploutus_env
ploutus_env.setup()
from ploutus import conf, mkt, prc, log

log.reset('', log.VERBOSE)

STRATEGY_NAME = "regression.smoke"
TRADING_DAY = "20161111"

conf.add("signal", ploutus_env.config_path("signals.conf"))
conf.add("symbol", ploutus_env.config_path("symbol_list.conf"))
conf.add("strategy", ploutus_env.config_path("strategy.conf"))
conf.add("risk", ploutus_env.config_path("risk.conf"))

files = [ploutus_env.replay_file()];


td = mkt.TdRander(pass_rate=1);
md = mkt.MdReplayer(files);
#md.run

#td = mkt.Td(
#        ip="tcp://58.246.96.150:20711",
#        broker="0129",
#        user="012983021061",
#        password="123456",
#        location="SHFE",
#        type=mkt.Td.USTP);

#md = mkt.Md(
#        ip="tcp://58.246.96.150:20712",
#        broker="0129",
#        user="01298302106103",
#        password="123456",
#        type=mkt.Md.USTP);


ts = mkt.Ts(td)
ss = mkt.Ss(md)
strat = prc.Strategy(STRATEGY_NAME, TRADING_DAY, ts, ss)
#strat.start()
#md.run()
