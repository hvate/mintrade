#!/usr/bin/env python2
# -*- coding: utf-8 -*-
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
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

# 各组件登记到 Engine，结束前按 策略 -> Md -> Ss -> Ts -> Td 关停并 join 后台线程
engine = mkt.Engine()
td = engine.add_td(mkt.TdRander(pass_rate=1), 'td_rander')
md = engine.add_md(mkt.MdReplayer([ploutus_env.replay_file()]), 'md_replayer')
ts = engine.add_ts(mkt.Ts(td))
ss = engine.add_ss(mkt.Ss(md))
strat = engine.add_strategy(prc.Strategy(STRATEGY_NAME, TRADING_DAY, ts, ss), STRATEGY_NAME)
strat.start()
md.run()
# 回放在本线程同步推送，Ts 在自己的线程上处理订单：等它处理完再关停
ts.wait_idle()
engine.shutdown()
