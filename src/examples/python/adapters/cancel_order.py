#!/usr/bin/env python2
# -*- coding: utf-8 -*-
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import ploutus_env
ploutus_env.setup()
from ploutus import accounts, mkt, prc, log

log.reset('', log.VERBOSE)

td = accounts.td("td_ustp")

tc = prc.Tcon(td)
tc.place_order("ag1706", 4100, "1", prc.Tcon.GFD, prc.Tcon.OPEN)
tc.place_order("rb1701", "2800", "1", prc.Tcon.IOC, prc.Tcon.OPEN)

print("to cancel: tc.cancel_order(id=<local id>) | tc. cancel_order(sysid='<sys id>')")
