#!/usr/bin/env python2
# -*- coding: utf-8 -*-
import sys
import os

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import ploutus_env
ploutus_env.setup()
from ploutus import accounts, mkt, prc, log

log.reset('', log.VERBOSE)
md = accounts.md("md_rem_trade")
td = accounts.td("td_rem")
tc_xspd = prc.Tcon(td)

tc_xspd.place_order("cu1712", "52500", "1", prc.Tcon.IOC, prc.Tcon.OPEN)


