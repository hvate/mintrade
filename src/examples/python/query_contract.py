#!/usr/bin/env python2
# -*- coding: utf-8 -*-
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ploutus_env
ploutus_env.setup()
from ploutus import mkt, db, prc, log

log.reset('', log.VERBOSE)

td = mkt.Td(
    #ip = "tcp://180.168.214.246:41205",
    #broker = "8070",
    #user = "500266",
    #password = "yykj1708",

    ip = "tcp://182.254.243.31:30001",
    broker = "9999",
    user = "193423",
    password = "120120120@hq",
    location = "cffex",
    appid = "simnow_client_test",
    authcode = "0000000000000000",
    type = mkt.Td.CTP)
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
