#!/usr/bin/env python2
# -*- coding: utf-8 -*-
"""DFITC XSPEED 期货 L1 五档 — minimal Md + TickDumper. C++ peer: demo_dfitc_md_dump."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ploutus_env

ploutus_env.setup()
from ploutus import mkt, db, prc, log

import adapter_md_dump

adapter_md_dump.run_md_dump(
    mkt, db, prc, log, ploutus_env,
    md_type=mkt.Md.XSPEED,
    prefix="DFITC",
    default_db="dfitc_futures",
)
