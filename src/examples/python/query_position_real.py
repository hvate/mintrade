#!/usr/bin/env python2
# -*- coding: utf-8 -*-
import os
import sys
import time
import datetime
from datetime import datetime

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ploutus_env
ploutus_env.setup()
from ploutus import mkt, db, prc, log

log.reset('',log.VERBOSE)

td = mkt.Td(
    ip = "tcp://180.168.214.246:41205",
    broker = "8070",
    user = "500266",
    password = "yykj1708",
    type = mkt.Td.CTP)
db = db.FileSysDb("xxxx")
# QueryDumper skips append when query_position_t.succeed=false; rebuild ploutus for query_t_pb2.
prc.QueryDumper(td, db, "output_position")
time.sleep(3)
