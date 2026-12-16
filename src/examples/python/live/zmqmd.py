#!/usr/bin/env python2
# -*- coding: utf-8 -*-
"""
ZeroMQ market data client (ZmqMd -> TickDumper).

Terminal 2, from repository root (server must be running):

  bash scripts/run-ploutus.sh python2 src/examples/python/live/zmqmd.py

Connects to PUB_ADDR / SVR_ADDR in zmqaddr.py (must match zmqsvr.py).
"""

import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import ploutus_env
ploutus_env.setup()
from ploutus import mkt, db, prc
from zmqaddr import *

md = mkt.ZmqMd(PUB_ADDR, SVR_ADDR)
time.sleep(1)
db = db.FileSysDb("zmq_futures")
_instrs = ploutus_env.config_path("instrs.txt")
with open(_instrs) as f:
   for instr in f:
      prc.TickDumper(md, db, instr, 1)

while True:
    time.sleep(60)
