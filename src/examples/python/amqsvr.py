#!/usr/bin/env python2
# -*- coding: utf-8 -*-
"""
AMQP market server example.

Run from repository root (not bare `python2 amqsvr.py` in this directory):

  bash scripts/run-ploutus.sh python2 src/examples/python/amqsvr.py

Requires RabbitMQ on host/port below. CTP Md (type=0) needs the CTP vendor SDK
under src/adapters/ctp and a libc_mod built with PLOUTUS_BUILD_CTP; otherwise
use AmqMd as the upstream market instead of CTP Md.
"""


import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ploutus_env
ploutus_env.setup()
from ploutus import mkt

svr = mkt.AmqSvr(
      market=mkt.Md(
          ip="tcp://182.254.243.31:30011",
          broker="9999",
          user="193423",
          password="120120120@hq",
          type=mkt.Md.CTP),
      host="localhost",
      port=5672,
      user="guest",
      password="guest")

while True:
    time.sleep(60)
