#!/usr/bin/env python2
# -*- coding: utf-8 -*-
"""
REM depth via Md subscription (EESQuoteApi OnQuoteUpdated), not Td query.

REM Td does not support query_order_t::DEPTH. Use mkt.Md.REM for futures L5
depth (bid/ask five levels). For stock L2 (l2_snapshot / l2_order / l2_trade)
use mkt.Md.REMD instead.
"""
from __future__ import print_function

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ploutus_env

ploutus_env.setup()
from ploutus import mkt, db, prc, log

# EQS front; location selects exchange: "sh" for stocks, empty/other for futures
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
