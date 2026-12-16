#!/usr/bin/env python2
# -*- coding: utf-8 -*-
import sys
import os

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import ploutus_env
ploutus_env.setup()
from ploutus import accounts, mkt, db, prc, log

# 账号 md_xtp：broker 填 client id，location 填 sh 或 sz
md = accounts.md("md_xtp")

db = db.FileSysDb("xtp_futures")
log.reset('', log.VERBOSE)

# make sure you have contracts in instrs.txt
with open(ploutus_env.config_path("instrs.txt")) as f:
    for instr in f:
        prc.TickDumper(md, db, instr)


