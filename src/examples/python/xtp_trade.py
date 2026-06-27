#!/usr/bin/env python2
# -*- coding: utf-8 -*-
import sys
import os

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ploutus_env
ploutus_env.setup()
from ploutus import mkt, prc, log

log.reset('', log.VERBOSE)
# make sure you set them correctly.
md = mkt.Md(
        ip="tcp://58.246.96.150:20712",
        broker="0", # client id
        user="012983021062",
        password="123456",
        location="sh", # or "sz"
        type=mkt.Md.XTP);
td = mkt.Td(
        ip="tcp://58.246.96.150:20711",
        broker="0", # client id
        user="012983021061",
        password="123456",
        location="sh", # or "sz"
        type=mkt.Td.XTP);

# make sure you have things set correctly.
tr = prc.CondTrader(md, td, "cu1612", ">0", "1", "35000", "bi")


