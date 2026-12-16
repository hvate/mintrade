'''
2026 Hvate
All rights reserved.
'''

import os
import re
import db
import prc
import time
import tool
import argparse
import numpy as np
import pandas as pd

from .protobuf.query_t_pb2 import *
from struct import *

def create_symbol_info_before_open(td_name, db_name, after_close_postfix, postfix):
    td = tool.get_td(td_name)
    database = db.FileSysDb(db_name)
    depth_file = "depth_" + after_close_postfix
    instr_file = "instr_" + after_close_postfix
    com_file = "com_" + after_close_postfix

    depth_file_before_open = "depth_" + postfix
    
    if not os.path.isfile(db_name + "/" + depth_file) or not os.path.isfile(db_name + "/" + instr_file) or not os.path.isfile(db_name + "/" + com_file):
        print "ERRO: CANNOT find after close files"
        return

    df_depth = parse_depth_file(db_name + "/" + depth_file)
    df_instr = parse_instr_file(db_name + "/" + instr_file)
    df_com = parse_comm_file(db_name + "/" + com_file)
    symbol_info = create_most_liquid_contract_info(df_depth, df_instr, df_com, 'volume')
    
    if not os.path.isfile(db_name + "/" + depth_file_before_open):
        print "Query Depth File"
        qd1 = prc.QueryDumper(td, database, depth_file_before_open)
        qd1.query_depth()
        time.sleep(5)

    df_depth_before_open = parse_depth_file(db_name + "/" + depth_file_before_open)
    symbol_info = update_max_min_before_open(symbol_info, df_depth_before_open)
    return symbol_info

def update_max_min_before_open(symbol_info, df_depth):
    for symbol in symbol_info.keys():
        contract = symbol_info[symbol]['contract']
        t1 = df_depth[df_depth.contract == contract]
        if len(t1) > 0:
            symbol_info[symbol]["max_price"] = t1.max_price.values[0]
            symbol_info[symbol]["min_price"] = t1.min_price.values[0]
        else:
            print "WARN: cannot find max/min price symbol", symbol, "contract", contract
    return symbol_info

#by_condition 'volume' or 'openInterest'
def create_symbol_info_after_close(td_name, db_name, postfix, by_condition):
    td = tool.get_td(td_name)
    database = db.FileSysDb(db_name)
    
    depth_file = "depth_" + postfix
    instr_file = "instr_" + postfix
    pos_file = "pos_" + postfix
    com_file = "com_" + postfix

    print "depth_file", depth_file
    print "instr_file", instr_file
    print "pos_file", pos_file
    print "com_file", com_file
    
    if not os.path.isfile(db_name + "/" + depth_file):
        print "Query Depth File"
        qd1 = prc.QueryDumper(td, database, depth_file)
        qd1.query_depth()
        time.sleep(5)
    else:
        print "Depth File already exist"
    df_depth = parse_depth_file(db_name + "/" + depth_file)
    
    if not os.path.isfile(db_name + "/" + instr_file):
        print "Query Instr File"
        qd2 = prc.QueryDumper(td, database, instr_file)
        qd2.query_instrument()
        time.sleep(5)
    else:
        print "Instr File already exist"
    df_instr = parse_instr_file(db_name + "/" + instr_file)

    if not os.path.isfile(db_name + "/" + pos_file):
        print "Query Pos File"
        qd3 = prc.QueryDumper(td, database, pos_file)
        qd3.query_position()
        time.sleep(5)
    else:
        print "Pos File already exist"

    if not os.path.isfile(db_name + "/" + com_file):
        qd4 = prc.QueryDumper(td, database, com_file)
        count = 0
        for contract in df_depth.contract:
            print "Query ", contract
            count += 1
            qd4.query_comission(str(contract))
            time.sleep(1)
        print "Query ", count, " contracts"
    else:
        print "commission file already exist"
    df_com = parse_comm_file(db_name + "/" + com_file)
    symbol_info = create_most_liquid_contract_info(df_depth, df_instr, df_com, by_condition)
    return symbol_info

def create_most_liquid_contract_info(df_depth, df_instr, df_comm, by_condition):
    symbol_info = dict()
    symbol_list = set(df_depth.symbol)

    for symbol in symbol_list:
        t = df_depth[df_depth.symbol == symbol]
        t = t.sort_values([by_condition], ascending = [False])
        contract = t.contract.iloc[0]
        contract1 = t.contract.iloc[1]
        print symbol + "->" + contract, symbol + "1->" + contract1

        if get_exchange_by_symbol(symbol) == "unknown":
            continue
        
        c = dict()
        c["symbol"] = symbol
        c["contract"] = contract
        c["exchange"] = get_exchange_by_symbol(symbol)

        t1 = df_depth[df_depth.contract == contract]
        t2 = df_instr[df_instr.contract == contract]
        t3 = df_comm[df_comm.contract   == contract]

        if not t1.empty and not t2.empty and not t3.empty:
            c["max_price"] = t1.max_price.values[0]
            c["min_price"] = t1.min_price.values[0]
            c["commission"] = round(t3.commission.values[0], 6)
            c["commission_yest"] = round(t3.commission_yest.values[0], 6)
            c["mode"] = t3.comm_mode.values[0]
            c["long_margin_ratio"] = round(t2.long_margin_ratio.values[0], 2)
            c["short_margin_ratio"] = round(t2.short_margin_ratio.values[0], 2)
            c["ticksize"] = t2.ticksize.values[0]
            c["multiplier"] = t2.multiplier.values[0]
            c["start_date"] = t2.open_date.values[0]
            symbol_info[symbol] = c
        else:
            print "ERRO: CANNOT find completed info for contract "+contract
        
        c1 = dict()
        c1["symbol"] = symbol + "1"
        c1["contract"] = contract1
        c1["exchange"] = get_exchange_by_symbol(symbol)

        t1 = df_depth[df_depth.contract == contract1]
        t2 = df_instr[df_instr.contract == contract1]
        t3 = df_comm[df_comm.contract   == contract1]

        if not t1.empty and not t2.empty and not t3.empty:
            c1["mode"] = t3.comm_mode.values[0]
            c1["max_price"] = t1.max_price.values[0]
            c1["min_price"] = t1.min_price.values[0]
            c1["commission"] = round(t3.commission.values[0], 6)
            c1["commission_yest"] = round(t3.commission_yest.values[0], 6)
            c1["long_margin_ratio"] = round(t2.long_margin_ratio.values[0], 2)
            c1["short_margin_ratio"] = round(t2.short_margin_ratio.values[0], 2)
            c1["ticksize"] = t2.ticksize.values[0]
            c1["start_date"] = t2.open_date.values[0]
            c1["multiplier"] = t2.multiplier.values[0]
            symbol_info[symbol + "1"] = c1
        else:
            print "ERRO: CANNOT find completed info for contract " + contract1
    return symbol_info

def get_exchange_by_symbol(symbol):
    if symbol in ["T", "TF", "IC", "IF", "IH"]:
        return "cffex"
    elif symbol in ["rb", "ru", "cu", "ag", "al", "au", "pb", "zn", "wr", "bu", "hc", "fu", "sn", "ni"]:
        return "shfe"
    elif symbol in ["y", "jm", "b", "l", "p", "j", "bb", "jd", "c", "cs", "pp", "m", "fb", "v", "i", "a"]:
        return "dce"
    elif symbol in ["MA", "JR", "WH", "OI", "RS", "RM", "RI", "TA", "SF", "LR", "PM", "ZC", "FG", "SR", "CF", "SM", "CY"]:
        return "zce"
    else:
        print "ERRO: unknown symbol", symbol
        return "unknown"
    
def parse_comm_file(comm_file):
    d_list = []
    with open(comm_file, 'rb') as f:
        bytes = f.read(4)
        while len(bytes) == 4:
            size = unpack("<L", bytes)[0]
            data = query_commission_result()
            data.ParseFromString(f.read(size))
            if not data.succeed:
                bytes = f.read(4)
                continue
            d = dict()
            d['contract'] = data.contract
            d['open_fixed'] = round(data.OpenRatioByVolume, 2)
            d['close_fixed'] = round(data.CloseRatioByVolume, 2)
            d['open_percentage'] = round(data.openRatioByMoney, 6)
            d['close_percentage'] = round(data.CloseRatioByMoney, 6)
            d['close_today_fixed'] = round(data.CloseTodayRatioByVolume, 2)
            d['close_today_percentage'] = round(data.CloseTodayRatioByMoney, 6)

            if d['open_fixed'] == 0 and d['close_fixed'] == 0:
                d['commission'] = (d['open_percentage'] + d['close_today_percentage']) / 2
                d['commission_yest'] = (d['open_percentage'] + d['close_percentage']) / 2
                d['comm_mode'] = 'percentage'
            else:
                d['commission'] = (d['open_fixed'] + d['close_today_fixed']) / 2
                d['commission_yest'] = (d['open_fixed'] + d['close_fixed']) / 2
                d['comm_mode'] = 'fixed'
                
            bytes = f.read(4)
            d_list.append(d)
    f.close()
    
    df = pd.DataFrame(d_list)
    #print df.contract
    #print df.symbol
    return df
    
def parse_instr_file(instr_file):
    f = open(instr_file, 'rb')
    bytes = f.read(4)
    size = unpack("<L", bytes)[0]
    instr_data = query_instrument_result()
    instr_data.ParseFromString(f.read(size))
    f.close()

    d_list = []
    for data in instr_data.data:
        #skip option contract
        if re.match("[a-zA-Z]+\d+[CP]\d+", data.contract) is not None:
            continue
        #skip contract such as "agefp"...
        if re.match("[a-zA-Z]+\d+", data.contract) is None:
            continue
        #skip spread contract
        if " " in data.contract:
            continue
        #skip option contract
        if "-" in data.contract:
            continue
        d = dict()
        d['contract'] = data.contract
        s = re.search("[a-zA-Z]+", d['contract'])
        if s is None:
            print "CANNOT find symbol in ", d['contract']
            d['symbol'] = ""
        else:
            d['symbol'] = s.group()
        d['ticksize'] = data.priceTick
        d['open_date'] = data.openDate
        d['multiplier'] = data.volumeMultiple
        d['long_margin_ratio'] = data.longMarginRatio
        d['short_margin_ratio'] = data.shortMarginRatio
        #print d
        d_list.append(d)
    df = pd.DataFrame(d_list)
    #print df.contract
    #print df.symbol
    return df

def parse_depth_file(depth_file):

    f = open(depth_file, 'rb')
    bytes = f.read(4)
    size = unpack("<L", bytes)[0]
    depth_data = query_depth_result()
    depth_data.ParseFromString(f.read(size))
    f.close()

    d_list = []
    for data in depth_data.data:
        #skip option contract
        if re.match("[a-zA-Z]+\d+[CP]\d+", data.contract) is not None:
            continue
        #skip contract such as "agefp"...
        if re.match("[a-zA-Z]+\d+", data.contract) is None:
            continue
        #skip spread contract
        if " " in data.contract:
            continue
        #skip option contract
        if "-" in data.contract:
            continue
        d = dict()
        d['contract'] = data.contract

        s = re.search("[a-zA-Z]+", d['contract'])
        if s is None:
            print "CANNOT find symbol in ", d['contract']
            d['symbol'] = ""
        else:
            d['symbol'] = s.group()
            
        d['volume'] = data.volume
        d['last_px'] = data.lastPrice
        d['open_px'] = data.openPrice
        d['low_px'] = data.lowestPrice
        d['high_px'] = data.highestPrice
        d['max_price'] = data.upperLimitPrice
        d['min_price'] = data.lowerLimitPrice
        d['openinterest'] = data.openInterest
        d['pre_close_px'] = data.preClosePrice

        #print d
        d_list.append(d)

    df = pd.DataFrame(d_list)
    #print df.contract
    #print df.symbol
    return df

