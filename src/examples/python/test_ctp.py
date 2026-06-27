#!/usr/bin/env python2
# -*- coding: utf-8 -*-
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ploutus_env
ploutus_env.setup()
from ploutus import mkt, prc, log
import time

class Rem(prc.PricerX):
    def __init__(self, md, td):
        super(Rem, self).__init__(md, td)
        self._local_id = 0

    def recv(self, response):
        print "response:", response
        #if response.HasField('local_id'):
        #    self._local_id = response.local_id
        if isinstance(response, prc.query_position_t) and not prc.query_result_failed(response):
            self.query_customercapital()

    def get_id(self):
        return self._local_id

if __name__ == "__main__":
    #log.reset("rem_td.log", log.INFO)
    log.reset("", log.VERBOSE)
    md = mkt.Md(
            ip="tcp://182.254.243.31:30011",
            broker="9999",
            user="193423",
            password="120120120@hq",
            location="cffex",
            type=mkt.Md.CTP);
    td = mkt.Td(
            ip="tcp://182.254.243.31:30001",
            broker="9999",
            user="193423",
            password="120120120@hq",
            location="cffex",
            appid="simnow_client_test",
            authcode="0000000000000000",
            type=mkt.Td.CTP);

    test = Rem(md, td)
    test.place_order("ag2607", 18287, 1, True, False, False)
    #test.subscribe("ag2607")
    #local_id = test.get_id()
    #time.sleep(2)
    #test.cancel_order(local_id)

    test.query_position()

    while True:
        time.sleep(3)
        test.query_position()
