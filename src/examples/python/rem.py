#!/usr/bin/env python2
# -*- coding: utf-8 -*-
"""
REM 期货行情落盘（L5 五档经 Md 订阅，非 Td query_depth）。

REM Td 不支持 query_order_t::DEPTH。期货五档用 mkt.Md.REM（OnQuoteUpdated）。
股票 L2 用 remd.py（mkt.Md.REMD）。
"""
from __future__ import print_function

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ploutus_env

ploutus_env.setup()
from ploutus import mkt, db, prc, log

IP = "tcp://183.129.220.106:40006"
BROKER = ""
USER = "000227"
PASSWORD = "7"
LOCATION = ""
OUTPUT_DB = "rem_futures"
INSTR_FILE = ploutus_env.config_path("instrs.txt")

log.reset("", log.VERBOSE)

md = mkt.Md(
    ip=IP,
    broker=BROKER,
    user=USER,
    password=PASSWORD,
    location=LOCATION,
    type=mkt.Md.REM,
)
fs = db.FileSysDb(OUTPUT_DB)

if not os.path.isfile(INSTR_FILE):
    print("Missing %s — add one contract per line." % INSTR_FILE, file=sys.stderr)
    sys.exit(1)

with open(INSTR_FILE) as f:
    for line in f:
        instr = line.strip()
        if instr:
            prc.TickDumper(md, fs, instr)

print("Subscribed REM depth via Md.REM; starting md.run()")
md.run()
