#!/usr/bin/env python2
# -*- coding: utf-8 -*-
"""
Generic L2 / depth market-data example: Md + TickDumper + FileSysDb.

Copy and set MD_TYPE / connection params. See docs/ADAPTERS.md.
"""
from __future__ import print_function

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import ploutus_env

ploutus_env.setup()
from ploutus import mkt, db, prc, log

# --- configure for your vendor (defaults: REMD) ---
MD_TYPE = mkt.Md.REMD
IP = "tcp://your-front:port"
BROKER = ""
USER = "your_user"
PASSWORD = "your_password"
LOCATION = ""
OUTPUT_DB = "l2_futures"
INSTR_FILE = ploutus_env.config_path("instrs.txt")

log.reset("", log.VERBOSE)

md = mkt.Md(
    ip=IP,
    broker=BROKER,
    user=USER,
    password=PASSWORD,
    location=LOCATION,
    type=MD_TYPE,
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

print("Subscribed via TickDumper; starting md.run() type=%s" % MD_TYPE)
md.run()
