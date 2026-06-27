#!/usr/bin/env python2
# -*- coding: utf-8 -*-
import sys
import os

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ploutus_env
ploutus_env.setup()
from ploutus import mkt, db, prc, log

md = mkt.Md(
        ip="tcp://183.129.220.106:40006",
        broker="",
        user="000227",
        password="7",
        type=mkt.Md.REM);

db = db.FileSysDb("rem_futures")
log.reset('', log.VERBOSE)
with open(ploutus_env.config_path("instrs.txt")) as f:
    for instr in f:
        prc.TickDumper(md, db, instr)

md.run()
