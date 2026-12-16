#!/usr/bin/env python2
# -*- coding: utf-8 -*-
"""
AMQP market server example.

Run from repository root (not bare `python2 amqsvr.py` in this directory):

  bash scripts/run-ploutus.sh python2 src/examples/python/live/amqsvr.py

Requires RabbitMQ on host/port below. CTP Md (type=0) needs the CTP vendor SDK
under src/adapters/ctp and a libc_mod built with PLOUTUS_BUILD_CTP; otherwise
use AmqMd as the upstream market instead of CTP Md.
"""


import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import ploutus_env
ploutus_env.setup()
from ploutus import accounts, mkt

svr = mkt.AmqSvr(
      market=accounts.md("md_ctp"),
      host="localhost",
      port=5672,
      user="guest",
      password="guest")

while True:
    time.sleep(60)
