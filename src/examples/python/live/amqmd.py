#!/usr/bin/env python2
# -*- coding: utf-8 -*-
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import ploutus_env
ploutus_env.setup()
from ploutus import mkt, db, prc

md = mkt.AmqMd(
      host="localhost",
      port=5672,
      user="guest",
      password="guest")
db = db.FileSysDb("amq_futures")
with open(ploutus_env.config_path("instrs.txt")) as f:
   for instr in f:
      prc.TickDumper(md, db, instr, 1)

while True:
    time.sleep(60)
