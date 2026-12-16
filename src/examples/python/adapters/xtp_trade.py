#!/usr/bin/env python2
# -*- coding: utf-8 -*-
import sys
import os

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import ploutus_env
ploutus_env.setup()
from ploutus import accounts, mkt, prc, log

log.reset('', log.VERBOSE)
# 账号 md_xtp_trade / td_xtp：broker 填 client id，location 填 sh 或 sz
md = accounts.md("md_xtp_trade")
td = accounts.td("td_xtp")

# make sure you have things set correctly.
tr = prc.CondTrader(md, td, "cu1612", ">0", "1", "35000", "bi")


