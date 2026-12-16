#!/usr/bin/env python2
# -*- coding: utf-8 -*-
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import ploutus_env
ploutus_env.setup()

from ploutus import accounts, mkt, prc, log

class Rem(prc.PricerX):
    def __init__(self, md, td):
        super(Rem, self).__init__(md, td)
        self._local_id = 0

    def recv(self, response):
        print "response:", response
        if response.HasField('local_id'):
            self._local_id = response.local_id
        if isinstance(response, prc.query_position_t) and not prc.query_result_failed(response):
            self.query_customercapital()

    def get_id(self):
        return self._local_id

if __name__ == "__main__":
    # VERBOSE enables PLOUTUS_LOGD in td_exchange_t.cpp (CTP PLACE / place_order path).
    #log.reset("rem_td.log", log.INFO)
    log.reset("", log.VERBOSE)
    sys.stderr.write("VERBOSE on: watch for 'Receive place_order response' / OnRspOrderInsert\n")
    md = accounts.md("md_ctp")

    td = accounts.td("td_ctp")

    test = Rem(md, td)
    test.place_order("ag2610", 16762, 6, True, False, False, 14103)
    #test.subscribe("ag2610")
    local_id = test.get_id()
    #time.sleep(2)
    #test.cancel_order(local_id)

    #test.query_position()

    while True:
        time.sleep(3)
        #test.query_position()
