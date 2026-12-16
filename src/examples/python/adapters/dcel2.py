#!/usr/bin/env python2
# -*- coding: utf-8 -*-
"""DCEL2 大商所 L2 — minimal Md + TickDumper. C++ peer: demo_md_l2_dump (vendor=dcel2)."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import ploutus_env

ploutus_env.setup()
from ploutus import mkt, db, prc, log

import adapter_md_dump

adapter_md_dump.run_md_dump(
    mkt, db, prc, log, ploutus_env,
    md_type=mkt.Md.DCEL2,
    prefix="DCEL2",
    default_db="dcel2_db",
    needs_broker=True,
    needs_location=True,
)
