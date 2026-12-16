#!/usr/bin/env python2
# -*- coding: utf-8 -*-
"""GXMD 国信期货 L5 — minimal Md + TickDumper. C++ peer: demo_md_l2_dump (vendor=gxmd)."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import ploutus_env

ploutus_env.setup()
from ploutus import mkt, db, prc, log

import adapter_md_dump

adapter_md_dump.run_md_dump(
    mkt, db, prc, log, ploutus_env,
    md_type=mkt.Md.GXL2,
    prefix="GXMD",
    default_db="gxmd_db",
    needs_broker=True,
    needs_location=True,
)
