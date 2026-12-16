#!/usr/bin/env python2
# -*- coding: utf-8 -*-
import sys
import os

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import ploutus_env
ploutus_env.setup()
from ploutus import accounts, mkt, db, prc, log

md = accounts.md("md_ustp")

db = db.FileSysDb("ustp_futures")
log.reset('', log.VERBOSE)
with open(ploutus_env.config_path("instrs.txt")) as f:
    for instr in f:
        prc.TickDumper(md, db, instr)


