# encoding: utf-8  
import sys
import os

sys.path.append(sys.argv[1] if len(sys.argv) > 1 else "build/debug")
from ploutus import *

log.reset('', log.VERBOSE)
td = mkt.Td(
        ip="tcp://121.34.252.196:9061",
        broker="",
        user="10050017",
        password="123456",
       	location="SH",
	investor="A111629054",
        type=mkt.Td.WIND);
tc_xspd = prc.Tcon(td)

tc_xspd.place_order("511990", "2.538", "500", 0, 1)#@1.合约代码 @2.价格　@3.数量　@4.订单类型(0:限价 其余查看顶点FixApi文档) @5.委托类别(1.买入 2.卖出 29.etf申购 30.etf赎回)                                
#tc_xspd.cancel_order("","");  
