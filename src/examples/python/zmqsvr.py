#!/usr/bin/env python2
# -*- coding: utf-8 -*-
"""
ZeroMQ market server example (CTP Md -> ZmqSvr).

Run from repository root:

  bash scripts/run-ploutus.sh python2 src/examples/python/zmqsvr.py

Endpoints (see zmqaddr.py): ZmqSvr binds SVR_ADDR; PUB socket PUB_ADDR.
Default ipc://zmq_svr and ipc://zmq_pub under /tmp (ZeroMQ ipc paths).
zmqmd.py connects as ZmqMd client to the same addresses.
"""

import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ploutus_env
ploutus_env.setup()
from ploutus import mkt
from zmqaddr import *

md = mkt.Md(
      ip="tcp://180.166.25.18:41213",
      broker="9080",
      user="11090075",
      password="110701",
      type=mkt.Md.CTP)

svr = mkt.ZmqSvr(md, SVR_ADDR, PUB_ADDR)

while True:
    time.sleep(60)
