#!/usr/bin/env python2
# -*- coding: utf-8 -*-
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import ploutus_env
ploutus_env.setup()
from ploutus import mkt, prc, log

log.reset('', log.VERBOSE)

files = [ploutus_env.replay_file("20161111")];

td = mkt.TdRander(pass_rate=1);
md = mkt.MdReplayer(files);

class P(prc.PricerX):
    def recv(self, response):
        # you can check response by isinstance(..., query_position_t, query_customercapital_t, ...)
        # before using info fields, call prc.query_result_failed(response) (succeed=false on TD ErrorID)
        print response

p = P(md, td)

p.subscribe('cu1701')

md.run()

p.place_order('cu1701', 100, 100, True)
