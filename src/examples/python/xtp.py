#!/usr/bin/env python2
# -*- coding: utf-8 -*-
import sys
import os

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ploutus_env
ploutus_env.setup()
from ploutus import mkt, db, prc, log

# make sure you have all parameters right.
md = mkt.Md(
        ip="tcp://58.246.96.150:20712",
        broker="1", # client id
        user="012983021062",
        password="123456",
        location="sh", # or "sz"
        type=mkt.Md.XTP);

db = db.FileSysDb("xtp_futures")
log.reset('', log.VERBOSE)

# make sure you have contracts in instrs.txt
with open(ploutus_env.config_path("instrs.txt")) as f:
    for instr in f:
        prc.TickDumper(md, db, instr)


