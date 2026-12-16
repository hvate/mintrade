#!/usr/bin/env python2
# -*- coding: utf-8 -*-
"""
Shared helpers for minimal adapter Md + TickDumper examples.

Each vendor script sets MD_TYPE and PREFIX, then calls run_md_dump().
Environment: PLOUTUS_<PREFIX>_MD_IP, _USER, _PASSWORD; optional _BROKER, _LOCATION, _DB.
"""
from __future__ import print_function

import os
import sys


def md_env(prefix, key, default=""):
    return os.environ.get("PLOUTUS_%s_MD_%s" % (prefix, key), default)


def require_md_env(prefix, key):
    value = md_env(prefix, key)
    if not value:
        print(
            "Required: export PLOUTUS_%s_MD_%s=..." % (prefix, key),
            file=sys.stderr,
        )
        sys.exit(1)
    return value


def run_md_dump(mkt, db, prc, log, ploutus_env, md_type, prefix, default_db,
                needs_broker=False, needs_location=False):
    ip = require_md_env(prefix, "IP")
    user = require_md_env(prefix, "USER")
    password = require_md_env(prefix, "PASSWORD")
    broker = md_env(prefix, "BROKER", "")
    location = md_env(prefix, "LOCATION", "")
    output_db = md_env(prefix, "DB", default_db)
    instr_file = ploutus_env.config_path("instrs.txt")

    if needs_broker and not broker:
        print(
            "Required: export PLOUTUS_%s_MD_BROKER=..." % prefix,
            file=sys.stderr,
        )
        sys.exit(1)

    log.reset("", log.VERBOSE)

    kwargs = dict(ip=ip, user=user, password=password, type=md_type)
    if broker or needs_broker:
        kwargs["broker"] = broker
    if location or needs_location:
        kwargs["location"] = location

    md = mkt.Md(**kwargs)
    fs = db.FileSysDb(output_db)

    if not os.path.isfile(instr_file):
        print("Missing %s — add one contract per line." % instr_file, file=sys.stderr)
        sys.exit(1)

    with open(instr_file) as f:
        for line in f:
            instr = line.strip()
            if instr:
                prc.TickDumper(md, fs, instr)

    print("Subscribed via TickDumper; starting md.run() type=%s db=%s" % (md_type, output_db))
    md.run()
