#!/usr/bin/env python2
# -*- coding: utf-8 -*-
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import ploutus_env
ploutus_env.setup()
from ploutus import accounts, mkt, prc, log

log.reset('', log.VERBOSE)
md = accounts.md("md_ustp")
td = accounts.td("td_ustp")

tr = prc.CondTrader(md, td, "cu1612", ">0", "1", "35000", "bi")


