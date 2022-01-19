from ploutus import *
import sys
import time

class Rem(prc.PricerX):
    def __init__(self, md, td):
        super(Rem, self).__init__(md, td)
        self._local_id = 0

    def recv(self, response):
        print "response:", response
        #if response.HasField('local_id'):
        #    self._local_id = response.local_id

    def get_id(self):
        return self._local_id

if __name__ == "__main__":
    #log.reset("rem_td.log", log.INFO)
    log.reset("", log.VERBOSE)
    md = mkt.Md(
            ip="tcp://180.168.146.187:10211",
            broker="9999",
            user="193423",
            password="120120@hq",
            location="cffex",
            type=mkt.Md.CTP);
    td = mkt.Td(
            ip="tcp://180.168.146.187:10201",
            broker="9999",
            user="193423",
            password="120120@hq",
            location="cffex",
            appid="simnow_client_test",
            authcode="0000000000000000",
            type=mkt.Td.CTP);

    test = Rem(md, td)
    #test.place_order("IF1912", 3905, 1, True, False, False)
    test.subscribe("i2201")
    #local_id = test.get_id()
    #time.sleep(2)
    #test.cancel_order(local_id)
    #test.query_position()

    while True:
        #test.query_customercapital()
        #test.query_position()
        time.sleep(3)
