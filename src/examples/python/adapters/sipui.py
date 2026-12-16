#!/usr/bin/env python2
# -*- coding: utf-8 -*-
"""SIPUI 沪深 L2 — minimal Md + TickDumper. C++ peer: demo_md_l2_dump (vendor=sipui)."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import ploutus_env

ploutus_env.setup()
from ploutus import mkt, db, prc, log

import adapter_md_dump

adapter_md_dump.run_md_dump(
    mkt, db, prc, log, ploutus_env,
    md_type=mkt.Md.SIPUI,
    prefix="SIPUI",
    default_db="sipui_db",
)
