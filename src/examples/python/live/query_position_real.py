#!/usr/bin/env python2
# -*- coding: utf-8 -*-
import os
import sys
import time
import datetime
from datetime import datetime

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import ploutus_env
ploutus_env.setup()
from ploutus import accounts, mkt, db, prc, log

log.reset('',log.VERBOSE)

td = accounts.td("td_CTPSF")
db = db.FileSysDb("xxxx")
# QueryDumper skips append when query_position_t.succeed=false; rebuild ploutus for query_t_pb2.
prc.QueryDumper(td, db, "output_position")
time.sleep(3)
