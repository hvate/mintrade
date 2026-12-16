#!/usr/bin/env python2
# -*- coding: utf-8 -*-
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import ploutus_env
ploutus_env.setup()
from ploutus import mkt, db, prc, log

log.reset('', log.VERBOSE)

files = [ploutus_env.replay_file()];

md = mkt.MdReplayer(files);
db = db.FileSysDb(ploutus_env.replay_dir())
prc.TickDumper(md, db, "cu1701", 1)

md.run()


