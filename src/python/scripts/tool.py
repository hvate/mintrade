
import os
import mkt

def get_td(name):
    if name == "MARKET":
        return mkt.TdMarket(-2)
    elif name =="PATS":
        return mkt.TdPats()
    elif name == "SIM":
        return mkt.TdRander(pass_rate=1)
    elif name == "USTP_PROD":
        return mkt.Td(
            ip="tcp://10.10.21.192:8002",
            broker="0129",
            user="012985010780",
            password="yykj1708",
            location="SHFE",
            type=mkt.Td.USTP);
    elif name == "USTP_PROD_01":
        return mkt.Td(
            ip="tcp://10.10.21.192:8002",
            broker="0129",
            user="01298501078001",
            password="yykj1708",
            location="SHFE",
            investor = "85010780",
            type=mkt.Td.USTP);
    elif name == "USTP_PROD_02":
        return mkt.Td(
            ip="tcp://10.10.21.192:8002",
            broker="0129",
            user="01298501078002",
            password="yykj1708",
            location="SHFE",
	    investor = "85010780",
            type=mkt.Td.USTP);
    elif name == "USTP_PROD_03":
        return mkt.Td(
            ip="tcp://10.10.21.192:8002",
            broker="0129",
            user="01298501078003",
            password="yykj1708",
	    investor = "85010780",
            location="SHFE",
            type=mkt.Td.USTP);
    elif name == "USTP_PROD_04":
        return mkt.Td(
            ip="tcp://10.10.21.192:8002",
            broker="0129",
            user="01298501078004",
            password="yykj1708",
            location="SHFE",
	    investor = "85010780",
            type=mkt.Td.USTP);
    elif name == "USTP_PROD_inter":
        return mkt.Td(
            ip="tcp://116.236.247.243:20711",
            broker="0129",
            user="012985010780",
            password="yykj1708",
            location="SHFE",
            type=mkt.Td.USTP);
    elif name == "USTP_62":
        return mkt.Td(
            ip="tcp://10.10.21.192:8002",
            broker="0129",
            user="012983021062",
            password="yykj1708",
            location="SHFE",
            type=mkt.Td.USTP);
    elif name == "USTP_62_inter":
        return mkt.Td(
            ip="tcp://116.236.247.243:20711",
            broker="0129",
            user="012983021062",
            password="123456",
            location="SHFE",
            type=mkt.Td.USTP);            
    elif name == "USTP_61":
        return mkt.Td(
            ip="tcp://10.10.21.192:8002",
            broker="0129",
            user="012983021061",
            password="yykj1708",
            location="SHFE",
            type=mkt.Td.USTP);
    elif name == "USTP_61_inter":
        return mkt.Td(
            ip="tcp://116.236.247.243:20711",
            broker="0129",
            user="012983021061",
            password="yykj1708",
            location="SHFE",
            type=mkt.Td.USTP);
    elif name == "USTP_6101":
        return mkt.Td(
            ip="tcp://10.10.21.192:8002",
            broker="0129",
            user="01298302106101",
            password="yykj1708",
            location="SHFE",
            type=mkt.Td.USTP);
    elif name == "USTP_6102":
        return mkt.Td(
            ip="tcp://10.10.21.192:8002",
            broker="0129",
            user="01298302106102",
            password="yykj1708",
            location="SHFE",
            type=mkt.Td.USTP);
    elif name == "USTP_6103":
        return mkt.Td(
            ip="tcp://10.10.21.192:8002",
            broker="0129",
            user="01298302106103",
            password="yykj1708",
            location="SHFE",
            type=mkt.Td.USTP);
    elif name == "USTP_6104":
        return mkt.Td(
            ip="tcp://10.10.21.192:8002",
            broker="0129",
            user="01298302106104",
            password="yykj1708",
            location="SHFE",
            type=mkt.Td.USTP);
    elif name == "REM_11":
        return mkt.Td(
            ip="tcp://172.222.5.119:20000",
            broker="tcp://172.222.5.109:20001",
            user="22900011",
            password="yykj1708",
            location="shfe",
            type=mkt.Td.REM);
    elif name == "REM_11_inter":
        return mkt.Td(
            ip="tcp://58.247.146.229:20000",
            broker="tcp://58.247.146.229:20001",
            user="22900011",
            password="yykj1708",
            location="shfe",
            type=mkt.Td.REM);
    elif name == "REM_11_1":
        return mkt.Td(
            ip="tcp://172.222.5.119:20000",
            broker="tcp://172.222.5.109:20001",
            user="229000111",
            password="yykj1708",
            location="shfe",
            type=mkt.Td.REM);
    elif name == "REM_11_1_inter":
        return mkt.Td(
            ip="tcp://58.247.146.229:20000",
            broker="tcp://58.247.146.229:20001",
            user="229000111",
            password="yykj1708",
            location="shfe",
            type=mkt.Td.REM);
    elif name == "REM_11_2":
        return mkt.Td(
            ip="tcp://172.222.5.119:20000",
            broker="tcp://172.222.5.109:20001",
            user="229000112",
            password="yykj1708",
            location="shfe",
            type=mkt.Td.REM);
    elif name == "REM_11_2_inter":
        return mkt.Td(
            ip="tcp://58.247.146.229:20000",
            broker="tcp://58.247.146.229:20001",
            user="229000112",
            password="yykj1708",
            location="shfe",
            type=mkt.Td.REM);
    elif name == "REM_11_3":
        return mkt.Td(
            ip="tcp://172.222.5.119:20000",
            broker="tcp://172.222.5.109:20001",
            user="229000113",
            password="yykj1708",
            location="shfe",
            type=mkt.Td.REM);
    elif name == "REM_11_3_inter":
        return mkt.Td(
            ip="tcp://58.247.146.229:20000",
            broker="tcp://58.247.146.229:20001",
            user="229000113",
            password="yykj1708",
            location="shfe",
            type=mkt.Td.REM);
    elif name == "REM_PROD":
        return mkt.Td(
            ip="tcp://172.222.5.119:20000",
            broker="tcp://172.222.5.109:20001",
            user="22900027",
            password="yykj1708",
            location="shfe",
            type=mkt.Td.REM);
    elif name == "REM_PROD_inter":
        return mkt.Td(
            ip="tcp://58.247.146.229:20000",
            broker="tcp://58.247.146.229:20001",
            user="22900027",
            password="yykj1708",
            location="shfe",
            type=mkt.Td.REM);
    elif name == "REM_PROD1":
        return mkt.Td(
            ip="tcp://172.222.5.119:20000",
            broker="tcp://172.222.5.109:20001",
            user="229000271",
            password="yykj1708",
            location="shfe",
            type=mkt.Td.REM);
    elif name == "REM_PROD2":
        return mkt.Td(
            ip="tcp://172.222.5.119:20000",
            broker="tcp://172.222.5.109:20001",
            user="229000272",
            password="yykj1708",
            location="shfe",
            type=mkt.Td.REM);
    elif name == "REM_PROD3":
        return mkt.Td(
            ip="tcp://172.222.5.119:20000",
            broker="tcp://172.222.5.109:20001",
            user="229000273",
            password="yykj1708",
            location="shfe",
            type=mkt.Td.REM);
    elif name == "CTP":
        return mkt.Td(
            ip="tcp://180.168.214.246:41205",
            broker="8070",
            user="500236",
            password="yykj1708",
            location="SHFE",
            type=mkt.Td.CTP);
    elif name == 'THCTP':
	return mkt.Td(
            ip="tcp://172.17.5.12:41205",
            broker="4020",
            user="10500069",
            password="yykj1708",
            location="SHFE",
            type=mkt.Td.CTP);
    elif name == 'CTPSIM':
	return mkt.Td(
            ip="tcp://180.168.146.187:10000",
            broker="9999",
            user="047171",
            password="dlmia",
            location="SHFE",
            type=mkt.Td.CTP);
    elif name == "CTPSF":
        return mkt.Td(
            ip="tcp://180.168.214.246:41205",
            broker="8070",
            user="500266",
            password="yykj1708",
            location="SHFE",
            type=mkt.Td.CTP);

    print "Error: unknown TD ", name
    return None

def get_md(name):
    if os.path.isfile(name):
        return mkt.MdReplayer([name])
    elif name == "USTP_62":
        return mkt.Md(
            ip="tcp://10.10.21.192:8005",
            broker="0129",
            user="012983021062",
            password="123456",
            type=mkt.Md.USTP);
    elif name == "USTP_62_inter":
        return mkt.Md(
            ip="tcp://116.236.247.243:20712",
            broker="0129",
            user="012983021062",
            password="123456",
            type=mkt.Md.USTP);
    elif name == "USTP_6202":
        return mkt.Md(
            ip="tcp://10.10.21.192:8005",
            broker="0129",
            user="01298302106202",
            password="123456",
            type=mkt.Md.USTP);
    elif name == "USTP_6202_inter":
        return mkt.Md(
            ip="tcp://116.236.247.243:20712",
            broker="0129",
            user="01298302106202",
            password="123456",
            type=mkt.Md.USTP);
    elif name == "USTP_6203_inter":
        return mkt.Md(
            ip="tcp://116.236.247.243:20712",
            broker="0129",
            user="01298302106203",
            password="123456",
            type=mkt.Md.USTP);
    elif name == "HTJS":
        return mkt.Md(
            ip="10.10.21.73",
            type=mkt.Md.HTJS);
    elif name == "GVA":
        return mkt.Md(
            ip="udp://233.54.1.100:30100",
            user="udp://172.222.5.27:23501",
            type=mkt.Md.GVA);
    elif name == "REM_11":
        return mkt.Md(
            ip="tcp://172.222.5.109:20006",
            broker="tcp://172.222.5.109:20001",
            user="22900011",
            password="yykj1708",
            location="SHFE",
            type=mkt.Md.REM);
    elif name == "REM_11_inter":
        return mkt.Md(
            ip="tcp://58.247.146.229:20006",
            broker="tcp://58.247.146.229:20001",
            user="22900011",
            password="yykj1708",
            location="SHFE",
            type=mkt.Md.REM);
    elif name == "REM_11_1_inter":
        return mkt.Md(
            ip="tcp://58.247.146.229:20006",
            broker="tcp://58.247.146.229:20001",
            user="229000111",
            password="yykj1708",
            location="SHFE",
            type=mkt.Md.REM);
    elif name == "REM_11_2_inter":
        return mkt.Md(
            ip="tcp://58.247.146.229:20006",
            broker="tcp://58.247.146.229:20001",
            user="229000112",
            password="yykj1708",
            location="SHFE",
            type=mkt.Md.REM);
    elif name == "REM_11_3_inter":
        return mkt.Md(
            ip="tcp://58.247.146.229:20006",
            broker="tcp://58.247.146.229:20001",
            user="229000113",
            password="yykj1708",
            location="SHFE",
            type=mkt.Md.REM);
    elif name == "CTP":
        return mkt.Md(
            ip="tcp://180.168.214.246:41213",
            broker="8070",
            user="500236",
            password="yykj1708",
            location="SHFE",
            type=mkt.Md.CTP);
    elif name == "CTPSF":
        return mkt.Md(
            ip="tcp://180.168.214.246:41213",
            broker="8070",
            user="500266",
            password="yykj1708",
            location="SHFE",
            type=mkt.Md.CTP);
    elif name == 'THCTP':
        return mkt.Md(
            ip="tcp://172.17.5.12:41213",
            broker="4020",
            user="10500069",
            password="yykj1708",
            location="SHFE",
            type=mkt.Md.CTP);
    elif name == 'CTPSIM':
	return mkt.Md(
            ip="tcp://180.168.146.187:10000",
            broker="9999",
            user="047171",
            password="dlmia",
            location="SHFE",
            type=mkt.Md.CTP);

    elif name == "HQCTP":
        return mkt.Md(
            ip="tcp://180.168.212.76:41213",
            broker="8000",
            user="83021061",
            password="032816",
            location="SHFE",
            type=mkt.Md.CTP);
        
    print "Error: unknonw MD ", name
    return None
