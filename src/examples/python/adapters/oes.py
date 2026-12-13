#!/usr/bin/env python2
# -*- coding: utf-8 -*-
"""OES (宽睿 MDS) L2 market data — minimal Md + TickDumper."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import ploutus_env

ploutus_env.setup()
from ploutus import mkt, db, prc, log

import adapter_md_dump

adapter_md_dump.run_md_dump(
    mkt, db, prc, log, ploutus_env,
    md_type=mkt.Md.OES,
    prefix="OES",
    default_db="oes_db",
)
