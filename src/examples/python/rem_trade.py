#!/usr/bin/env python2
# -*- coding: utf-8 -*-
import sys
import os

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ploutus_env
ploutus_env.setup()
from ploutus import mkt, prc, log

log.reset('', log.VERBOSE)
md = mkt.Md(
        ip="tcp://183.129.220.106:40006",
        broker="tcp://183.129.220.106:50000",
        user="000227",
        password="7",
        location="shfe",
        type=mkt.Md.REM);
td = mkt.Td(
        ip="tcp://183.129.220.106:40000",
        broker="tcp://183.129.220.106:50000",
        user="000227",
        password="7",
        location="shfe",
        type=mkt.Td.REM);
tc_xspd = prc.Tcon(td)

tc_xspd.place_order("cu1712", "52500", "1", prc.Tcon.IOC, prc.Tcon.OPEN)


