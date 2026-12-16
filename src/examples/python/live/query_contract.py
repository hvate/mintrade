#!/usr/bin/env python2
# -*- coding: utf-8 -*-
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import ploutus_env
ploutus_env.setup()
from ploutus import accounts, mkt, db, prc, log

log.reset('', log.VERBOSE)

td = accounts.td("td_ctp")
database = db.FileSysDb("xxxx")
# per-contract commission query (same as symbol_info_process com_file loop)
qd = prc.QueryDumper(td, database, "output_contract")
with open(ploutus_env.config_path("instrs.txt")) as f:
    for instr in f:
        instr = instr.strip()
        if not instr:
            continue
        qd.query_commission(instr)
        time.sleep(3)
