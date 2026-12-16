# -*- coding: utf-8 -*-
'''
2026 Hvate
All rights reserved.

tool — 按名字取 Td / Md。内置几个仿真名字；其余名字是柜台账号，从本地账号文件或环境变量读（见 accounts.py），
交易账号名为 td_<名字>，行情账号名为 md_<名字>，如 get_td("CTP") 读账号 td_CTP。
'''

import os
from . import mkt
from . import accounts

def get_td(name):
    if name == "MARKET":
        return mkt.TdMarket(-2)
    elif name == "PATS":
        return mkt.TdPats()
    elif name == "SIM":
        return mkt.TdRander(pass_rate=1)
    return accounts.td("td_" + name)

def get_md(name):
    if os.path.isfile(name):
        return mkt.MdReplayer([name])
    return accounts.md("md_" + name)
