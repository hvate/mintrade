/*
 * 2026 Hvate
 * All rights reserved.
 */
#include "sipui2wap.h"
#include "tshmarket.h"
#include "tszmarket.h"
#include "thkmarket.h"
#include "tnqmarket.h"
#include "tinemarket.h"
#include "tdcemarket.h"
#include "tshfemarket.h"
#include "tshopmarket.h"
#include "tszopmarket.h"
#include "tczcemarket.h"
#include "tshhkmarket.h"
#include "tszhkmarket.h"
#include "tzzzsmarket.h"
#include "tcffexmarket.h"

#include <map>
#include <string>
#include <vector>
#include <fstream>
#include <iostream>
#include <string.h>

#include <time.h>
#include <assert.h>

std::string tstoHex(const char* s, const int iLen, int iSplit = 16)
{
    std::string ret;
    int iCount = 0;
    char tmp[4] = { 0 };
    while (iCount < iLen)
    {
        snprintf(tmp, sizeof(tmp), "%02x", *s++);
        ret += std::string(tmp);
        ++iCount;
        if (iCount > 0 && iCount % iSplit == 0) ret += "\n";
        else ret += " ";
    }
    return ret;
}


std::vector<std::string> sepstr(const std::string& sStr, const std::string& sSep, bool withEmpty = false)
{
    std::vector<std::string> vt;
    std::string::size_type pos = 0;
    std::string::size_type pos1 = 0;

    while (true)
    {
        std::string s;
        pos1 = sStr.find_first_of(sSep, pos);
        if (pos1 == std::string::npos)
        {
            if (pos + 1 <= sStr.length())
            {
                s = sStr.substr(pos);
            }
        }
        else if (pos1 == pos)
        {
            s = "";
        }
        else
        {
            s = sStr.substr(pos, pos1 - pos);
            pos = pos1;
        }

        if (withEmpty)
        {
            vt.push_back(s);
        }
        else
        {
            if (!s.empty())
            {
                vt.push_back(s);
            }
        }

        if (pos1 == string::npos)
        {
            break;
        }

        pos++;
    }
    return vt;
}

std::string to_upper(const std::string &s)
{
    std::string sString = s;
    for (auto iter = sString.begin(); iter != sString.end(); ++iter)
    {
        *iter = toupper(*iter);
    }

    return sString;
}


const std::string g_sCodeUpdateVersion = "2019-1-8 update add sz ZS 2009";

#define MAX_TEST_TAGS_COUNT 99/*����ʱ��99����ǩ�͹��ˡ�*/
#define RECONNECT_TIME 2
T_SSCTAG g_subTags[MAX_TEST_TAGS_COUNT];
unsigned int g_iReconnectTime = RECONNECT_TIME;//����ʱ��
bool g_bOpenDataLogger = false;//���ð����¼��־�Ĺ���
int g_SubTagCount = 0;//��ǰ���ĵ�����
std::string g_sGrepKey;

struct codeSumInfo
{
    long lCurTime;

    codeSumInfo()
    {
        this->lCurTime = 0;
    }
    codeSumInfo & operator=(codeSumInfo& st)
    {
        this->lCurTime = st.lCurTime;
        return *this;
    }

};
std::map<std::string, codeSumInfo> g_mCodeTypeCount;
std::map<std::string, std::vector<std::string> > g_mLogContent;//key=name,value=content
bool g_bLogThreadTerminal = false;


static void __stdcall OnNotifyMsg(TPKG_SIP* pPkg, CBPARAM pParam);//ϵͳ��Ϣ�Ļص���������
static const char* GetErrDes(T_I32 icode);
void _cdecl DoMsg(T_SIPTAGMSG* ptag, void* pParam);//������Ϣ�Ĵ�������

void _cdecl OnReadSc(T_SCITEMEX scs[], unsigned int uitems, void* pParam);//������Ļص���������


//todo
struct stdParam
{
    int iPos;
    int iSize;
    std::string sTickValueType;
    std::string sChinaName;
    //int iWidth;
};
std::map<int, std::vector<stdParam> > mTickFormat;



class SipV2UITest : public CSipUi2 {
public:
    SipV2UITest(const char* address, int port, int heartbeat, const char* user, const char* password, int mode, bool asyn)
        : address_(address)
        , port_(port)
        , user_(user)
        , password_(password)
        , heartbeat_(heartbeat)
        , mode_(mode)
        , asyn_(asyn)
        , bConstantPosPrint_(true)
    {
        ableSubscribe_ = false;

#ifdef _WIN32
#ifndef _WIN64
        const std::string sDllPath = "sipui2.dll";
#else
        const std::string sDllPath = "sipui2x64.dll";
#endif
#else//linux
        const std::string sDllPath = "libsipui2x64.so";
#endif

        if (Load(sDllPath.c_str())) 
        {
            std::cout << "load:" << sDllPath << std::endl;
        }
        else 
        {
            std::cout << "load " << sDllPath << "  failed!" << std::endl;
        }

    }

    ~SipV2UITest() { }

    int Start() 
    {
        if (!UIOpen(OnNotifyMsg, this)) 
        {
            std::cout << "ui open error!" << std::endl;
            return -1;
        }

        SIPRET rt = UISetKeepAlive(heartbeat_, 30, 1, 3);
        std::cout << "set keepalive heartbeat:" << heartbeat_ << ",ret:" << rt << "," << GetErrDes(rt) << std::endl;

        rt = UIConnect(address_.c_str(), port_, user_.c_str(), password_.c_str(), mode_, asyn_);
        std::cout << "connect ret:" << rt << "," << GetErrDes(rt) << ",asyn_:" << (asyn_?"true":"false") << std::endl;
        if (rt != SIPE_OK)
        {
            std::cout << "ui login error! code: " << GetErrDes(rt) << std::endl;
        }
        return 0;
    }


    void setConnectInfo(std::string ip, int port, std::string user, std::string pass)
    {
        address_ = ip;
        port_ = port;
        user_ = user;
        password_ = pass;
    }

    void Stop() {
        UIDisconnect();
        UIClose();
    }
    void setSubscribeAble() { ableSubscribe_ = true; };
    inline void setConsistantPositionPrint(bool b) { bConstantPosPrint_ = b; }
    inline bool getConsistantPositionPrint() { return bConstantPosPrint_; }
    inline bool getAsynStatus() { return asyn_; };

private:
    std::string address_;
    int port_;
    std::string user_;
    std::string password_;
    int heartbeat_;
    int mode_;
    bool asyn_;
    bool ableSubscribe_;
    bool bConstantPosPrint_;

};

static const char* GetErrDes(T_I32 icode) 
{
    static const char* pnull = "NULL";
    static const struct MSGCODE {
        T_I32		icode;	///< ������
        const char* sdes;	///< ��������
    }errcode[] =
    {
        //����
        { SIPE_OK, "OK" },
        { SIPE_ERR, "ERROR" },
        { SIPE_ERRHANDLE, "INVALID_SIPHANDLE" },

        //TCPͨѶ��
        { SIPE_TCPCONNECTERR, "SIPE_TCPCONNECTERR" },
        { SIPE_PROXY_CONNECTERR, "SIPE_PROXY_CONNECTERR" },
        { SIPE_PROXY_AUTHERR, "SIPE_PROXY_AUTHERR" },
        { SIPE_DISCONNECT, "SIPE_DISCONNECT" },
        { SIPE_TCPIOERR, "SIPE_TCPIOERR" },

        //TCP��Ϣ��
        { SIPE_TCPMSGERR, "SIPE_TCPMSGERR" },
        { SIPE_TIMEOUT, "SIPE_TIMEOUT" },

        //��Ϣ��������
        { SIPE_PKGFMT, "SIPE_PKGFMT" },

        //Э���
        { SIPE_PKGCODE, "SIPE_PKGCODE" },
        { SIPE_PKGDATA, "SIPE_PKGDATA" },
        { SIPE_ASYNCONNECTOK, "SIPE_ASYNCONNECTOK" },
        { SIPE_ASYNCONNECTERR, "SIPE_ASYNCONNECTERR" },

        //Ӧ�ò�
        { SIPE_VERSION, "SIPE_VERSION" },
        { SIPE_NOUSER, "SIPE_NOUSER" },
        { SIPE_USERAUTH, "SIPE_USERAUTH" },
        { SIPE_NOPOWER, "SIPE_NOPOWER" },
        { SIPE_NOTAG, "SIPE_NOTAG" },
        { SIPE_NODATA, "SIPE_NODATA" },
        { SIPE_MSGTYPE, "SIPE_MSGTYPE" },
        { SIPE_MSGSIZE, "SIPE_MSGSIZE" },

        { SIPE_DATALINE, "SIPE_DATALINE" },
        { SIPE_DSLCONFULL, "SIPE_DSLCONFULL" },

        { SIPE_TAGMSGSEQNO, "SIPE_TAGMSGSEQNO" },

        { SIPE_IPERR, "SIPE_IPERR" },
        { SIPE_MACERR, "SIPE_MACERR" },

        { SIPE_CONNECTFULL, "SIPE_CONNECTFULL" },
        { SIPE_SSCFULL, "SIPE_SSCFULL" },
        { SIPE_USERLOCKED,"SIPE_USERLOCKED" },
        { SIPE_USEREXDATE ,"SIPE_USEREXDATE"},

        { SIPE_ERRARGS, "SIPE_ERRARGS" },
        { SIPE_DSLMAINEXIST, "SISIPE_DSLMAINEXIST" },
        { SIPE_SVRMEMERR, "SIPE_SVRMEMERR" },

       // { SIPE_USEREXDATE ,"SIPE_USEREXDATE"},

        { SIPE_SVREXIST, "SIPE_SVREXIST" },

        { SIPE_TDAUSERERR, "SIPE_TDAUSERERR" },
        { SIPE_TAGNOTSUBSCRIPT, "SIPE_TAGNOTSUBSCRIPT" },
        { SIPE_TDAUSERFULL, "SIPE_TDAUSERFULL" },
        { SIPE_TDANOUSERID, "SIPE_TDANOUSERID" }
    };
    T_U32 i, un = sizeof(errcode) / sizeof(MSGCODE);
    for (i = 0; i < un; i++)
        if (errcode[i].icode == icode)
            return errcode[i].sdes;
    return pnull;
}




template<typename T>
std::string arrToStr(T * p, int iCount, std::string link = ",")
{
    std::string ret = "[";
    for (int i = 0; i < iCount; i++)
    {
        if (i != 0) ret += link;
        //ret += std::to_string(p[i]);//todo
    }
    ret += "]";
    return ret;
}


/*
*  ����ͨ��ʱ��ṹ��
*/
struct DateTimeInfo
{
public:
    DateTimeInfo()
    {
        time_t rawtime;
        struct tm * timeinfo;

        time(&rawtime);
        timeinfo = localtime(&rawtime);
        nYear = timeinfo->tm_year + 1900;
        nMonth = timeinfo->tm_mon + 1;
        nDay = timeinfo->tm_mday;
        nHour = timeinfo->tm_hour;
        nMinute = timeinfo->tm_min;
        nSecond = timeinfo->tm_sec;
    };
    unsigned int nYear;
    unsigned int nMonth;
    unsigned int nDay;
    unsigned int nHour;
    unsigned int nMinute;
    unsigned int nSecond;
};



void _cdecl DoMsg(T_SIPTAGMSG* ptag, void* pParam) {
    //SipV2UITest* pcls = (SipV2UITest*)pParam;
    char *pDataContent = (char*)ptag->MsgData;
    long long  nLocalTime = 0;
    //static int iOrderInc = 1;



    if (ptag->MsgType == 995 || ptag->MsgType == 996)
    {
        //std::cout << "recv data from server " << std::endl;
        return;//ϵͳ��Ϣ���ɰ汾��α����
    }
    else if (ptag->MsgType == 997)//Ӧ�ò�����
    {
        std::string sHeartBeat((char*)&ptag->MsgData,ptag->MsgDataSize);
        std::cout << "heart beat:" << sHeartBeat << std::endl;
        return;
    }
    std::string sCode = std::string(ptag->Code);
    if (!g_sGrepKey.empty() && sCode.find(g_sGrepKey) == std::string::npos)
    {
        return;
    }

    DateTimeInfo timeinfo;
    static int iOrderInc = 1;
    std:;cout << timeinfo.nHour << ":" << timeinfo.nMinute << ":" << timeinfo.nSecond << "["
        << iOrderInc++ << "][uid=" << ptag->SeqNum << "] {" << sCode << "}  len:" << ptag->MsgDataSize << ",type:" << ptag->MsgType
        << "--->\n\n";




    switch (ptag->MsgType)
    {
    case 995:
    {
        //ϵͳ��Ϣ������
        std::cout << "heart beat:" << std::string((char*)ptag->MsgData, ptag->MsgDataSize) << std::endl;
        break;
    }
    case 1000://SH ZK
    {
        PSH_StockIndex data = reinterpret_cast<PSH_StockIndex>(pDataContent);
        std::cout << "sh zk,time:" << data->nTime << std::endl
            << ",open:" << data->nOpenIndex
            << ",low:" << data->nLowIndex << ",high:" << data->nHighIndex << ",now:" << data->nLastIndex << std::endl
            << "<,volume:" << data->iTotalVolume << ",turnover:" << data->iTurnover
            << std::endl;
        break;
    }
    case 1001://SH ZC
    {
        PSH_StockStepTrade data = reinterpret_cast<PSH_StockStepTrade>(pDataContent);
        std::cout << "sh zc,time:" << data->nTradeTime << std::endl
            << ",local:" << nLocalTime << ",seq:" << ptag->SeqNum << ",filler:" << ptag->Filler << std::endl
            << ",len:" << ptag->MsgDataSize << "|index:" << data->nTradeIndex
            << ",channel:" << data->nTradeChannel << std::endl
            << ",[" << data->cTradeBSflag << "]price:" << data->nTradePrice << std::endl
            << ",count:" << data->iTradeQty << ",money:" << data->iTradeMoney << std::endl
            << ",buyno:" << data->iTradeBuyNo << ",sell no:" << data->iTradeSellNo << std::endl
            << std::endl;
        break;
    }
    case 1002://SH WD
    case 2002://SZ WD
    {
        int iCount = (reinterpret_cast<POrderQueueHead>(pDataContent))->nItem;
        std::string sMarket = (ptag->MsgType == 1002) ? "SH" : "SZ";
        std::cout << sMarket << " WD,loca time:" << nLocalTime << std::endl;
        for (int i = 0; i < iCount; i++)
        {
            char* pData = pDataContent + sizeof(Stock_OrderQueue_Head) + i * sizeof(Stock_OrderQueue);
            POrderQueueItem data = reinterpret_cast<POrderQueueItem>(pData);
            //std::stringstream oss;
            int sum = 0;
            for (int k = 0; k < data->nABItems; k++)
            {
                //oss << data->nABVolume[k] << " ";
                sum += data->nABVolume[k];
            }
            std::cout << "<" << i << ">" << "time:" << data->nTime << " " << (data->nSide == 66 ? "bid" : "sell") << std::endl
                << " p:" << data->nPrice << ",orders:" << data->nOrders << ",ABItem:" << data->nABItems
                << std::endl;
                //<< "[" << oss.str() << "]=" << sum << std::endl;
        }

        break;
    }
    case 1004://SH L2
    {

        PSH_StockMarketDataL2 data = reinterpret_cast<PSH_StockMarketDataL2>(pDataContent);
        std::cout << "sh L2,time:" << data->nTime << std::endl
            << ",local:" << nLocalTime << ",seq:" << ptag->SeqNum << ",filler:" << ptag->Filler << std::endl
            << ",len:" << ptag->MsgDataSize << ",status:" << data->nStatus
            << ",preclose:" << data->uPreClose << ",open:" << data->uOpen << std::endl
            << ",high:" << data->uHigh << ",low:" << data->uLow << ",match:" << data->uMatch
            << ",tradenum:" << data->uNumTrades << ",volume:" << data->iVolume << ",money:" << data->iTurnover << std::endl
            << ",sTradingPhraseCode:" << data->sTradingPhraseCode
            << std::endl;
        break;
    }
    case 1005://SH L1
    {
        PSH_StockMarketDataL1 d = reinterpret_cast<PSH_StockMarketDataL1>(pDataContent);
        std::cout << "sh L1 time:" << d->nTime << ",status:" << d->nStatus << std::endl
            << "preclose:" << d->uPreClose << "o:" << d->uOpen << ",h:" << d->uHigh << ",l:" << d->uLow << ",match:" << d->uMatch << std::endl
            << ",ask price:" << arrToStr<T_U32>(d->uAskPrice, sizeof(d->uAskPrice) / sizeof(T_U32)) << std::endl
            << ",ask vol:" << arrToStr<T_U32>(d->uAskVol, sizeof(d->uAskVol) / sizeof(T_U32)) << std::endl
            << ",bid price:" << arrToStr<T_U32>(d->uBidPrice, sizeof(d->uBidPrice) / sizeof(T_U32)) << std::endl
            << ",bid vol:" << arrToStr<T_U32>(d->uBidVol, sizeof(d->uBidVol) / sizeof(T_U32))
            << ",bishu:" << d->uNumTrades << ",volume:" << d->iVolume << ",turnover:" << d->iTurnover
            << ",h limit:" << d->uHighLimited << ",l limit:" << d->uLowLimited
            << "tradeingpphasecode:" << d->sTradingPhaseCode
            << std::endl;
        break;
    }
    case 1010://SH ATP L2
    case 1013://SH ATP L1
    {
        PSH_ATPMarketData d = reinterpret_cast<PSH_ATPMarketData>(pDataContent);

        std::cout << "sh ATP " << (ptag->MsgType == 1010 ? "L2" : "L1") << " time:" << d->nTime << std::endl
            << ",local:" << nLocalTime << ",seq:" << ptag->SeqNum << ",filler:" << ptag->Filler << std::endl
            << ",len:" << ptag->MsgDataSize << ",status:" << d->nStatus
            << ",close:" << d->uClosePx << ",trade_num:" << d->uNumTrades << std::endl
            << ",volume:" << d->iVolume << ",turnover:" << d->iTurnover
            << ",weituo bid vol:" << d->iTotalBidVol << ",ask vol:" << d->iTotalAskVol << std::endl
            //<< ",cedan:" << std::endl
            << ",ask vol:" << arrToStr<T_U32>(d->uAskVol, sizeof(d->uAskVol) / sizeof(T_U32)) << std::endl
            << ",bid vol:" << arrToStr<T_U32>(d->uBidVol, sizeof(d->uBidVol) / sizeof(T_U32))
            << std::endl;
        break;
    }
    case 1011://SH ATP ZC
    {
        PSH_ATPStepTrade d = reinterpret_cast<PSH_ATPStepTrade>(pDataContent);
        std::cout << "sh atp zc,time:" << d->nTradeTime << std::endl
            << ",local:" << nLocalTime << ",seq:" << ptag->SeqNum << ",filler:" << ptag->Filler << std::endl
            << ",len:" << ptag->MsgDataSize << "|index:" << d->nTradeIndex
            << ",channel:" << d->nTradeChannel << std::endl
            << ",[" << d->cTradeBSflag << "]price:" << d->nTradePrice << std::endl
            << ",count:" << d->iTradeQty << ",money:" << d->iTradeMoney << std::endl
            << ",buyno:" << d->iTradeBuyNo << ",sell no:" << d->iTradeSellNo << std::endl
            << std::endl;
        break;
    }
    case 1012://SH ATP WD
    {
        int iCount = (reinterpret_cast<PSH_ATPOrderQueueHead>(pDataContent))->nItem;
        std::string sMarket = "SH";
        std::cout << sMarket << " ATP WD,loca time:" << nLocalTime << std::endl;
        for (int i = 0; i < iCount; i++)
        {
            char* pData = pDataContent + sizeof(PSH_ATPOrderQueueHead) + i * sizeof(T_SH_ATPOrderQueueItem);
            PSH_ATPOrderQueueItem data = reinterpret_cast<PSH_ATPOrderQueueItem>(pData);
            //std::stringstream oss;
            int sum = 0;
            for (int k = 0; k < data->nABItems; k++)
            {
                //oss << data->nABVolume[k] << " ";
                sum += data->nABVolume[k];
            }
            std::cout << "<" << i << ">" << "time:" << data->nTime << " " << (data->nSide == 66 ? "bid" : "sell") << std::endl
                << " p:" << data->nPrice << ",orders:" << data->nOrders << ",ABItem:" << data->nABItems
                 << std::endl;
        }

        break;
    }
    case 2000://SZ ZK ָ������
    {
        PSZ_StockIndex data = reinterpret_cast<PSZ_StockIndex>(pDataContent);
        std::cout << "sz zk,time:" << data->nTime << std::endl
            << "open:" << data->nOpenIndex << ",new:" << data->nLastIndex
            << ",high:" << data->nHighIndex << ",low:" << data->nLowIndex << std::endl
            << ",volume:" << data->iTotalVolume << ",turnover:" << data->iTurnover
            << std::endl;
        break;
    }
    case 2001://SZ ZC
    {
        PSZ_StockStepTrade data = reinterpret_cast<PSZ_StockStepTrade>(pDataContent);
        std::cout << "sz zc ,server time:" << nLocalTime << ",time:" << data->i64TransactTime << std::endl
            << ",seq:" << data->i64ApplSeqNum
            << ",price:" << data->i64LastPx << ",count:" << data->i64LastQty << std::endl
            << ",streamid:" << std::string(data->sMDStreamID, sizeof(data->sMDStreamID)) << "(" << tstoHex(data->sMDStreamID, sizeof(data->sMDStreamID)) << ")" << std::endl
            << ",securityid:" << data->sSecurityID << "(" << tstoHex(data->sSecurityID, sizeof(data->sSecurityID)) << ")" << std::endl
            << ",securityidsource:" << data->sSecurityIDSource << "(" << tstoHex(data->sSecurityIDSource, sizeof(data->sSecurityIDSource)) << ")" << std::endl
            << std::endl;
        break;
    }
    case 2003://sz zw
    {
        PSZ_StockStepOrder data = reinterpret_cast<PSZ_StockStepOrder>(pDataContent);
        std::cout << "sz zw ,server time:" << nLocalTime << ",time:" << data->i64TransactTime << std::endl
            << ",seq:" << data->i64ApplSeqNum << ",price:" << data->i64Price << ",count:" << data->i64OrderQty << std::endl;
        break;
    }
    case 2004://SZ L2
    {
        PSZ_StockMarketDataL2 data = reinterpret_cast<PSZ_StockMarketDataL2>(pDataContent);
        std::cout << "sz L2 time:" << data->nTime << std::endl
            << ",status:" << data->nStatus << ",preclose:" << data->uPreClose << std::endl
            << ",open:" << data->uOpen << ",match:" << data->uMatch << ",higt:" << data->uHigh << ",low:" << data->uLow << std::endl
            << ",ask price:" << arrToStr<T_U32>(data->uAskPrice, sizeof(data->uAskPrice) / sizeof(T_U32)) << std::endl
            << ",ask vol:" << arrToStr<T_U32>(data->uAskVol, sizeof(data->uAskVol) / sizeof(T_U32)) << std::endl
            << ",bid price:" << arrToStr<T_U32>(data->uBidPrice, sizeof(data->uBidPrice) / sizeof(T_U32)) << std::endl
            << ",bid vol:" << arrToStr<T_U32>(data->uBidVol, sizeof(data->uBidVol) / sizeof(T_U32))
            << std::endl;
        break;
    }
    case 2005://SZ L1
    {
        std::cout << "sz L1...todo" << std::endl;
        break;
    }
    case 2009://SZ ZS������������ݵĺϲ�
    {
        PSZ_StockStepData pZSdata = reinterpret_cast<PSZ_StockStepData>(pDataContent);
        if (pZSdata->type == 1)//SZ ZC 2001
        {
            PSZ_StockStepTrade data = &pZSdata->data.trans;
            std::cout << "sz zc from zs ,server time:" << nLocalTime << ",time:" << data->i64TransactTime << std::endl
                << ",seq:" << data->i64ApplSeqNum
                << ",price:" << data->i64LastPx << ",count:" << data->i64LastQty << std::endl
                << ",streamid:" << std::string(data->sMDStreamID, sizeof(data->sMDStreamID)) << "(" << tstoHex(data->sMDStreamID, sizeof(data->sMDStreamID)) << ")" << std::endl
                << ",securityid:" << data->sSecurityID << "(" << tstoHex(data->sSecurityID, sizeof(data->sSecurityID)) << ")" << std::endl
                << ",securityidsource:" << data->sSecurityIDSource << "(" << tstoHex(data->sSecurityIDSource, sizeof(data->sSecurityIDSource)) << ")" << std::endl
                << std::endl;
        }
        else if (pZSdata->type == 2)//SZ ZW 2003
        {
            PSZ_StockStepOrder data = &pZSdata->data.order;
            std::cout << "sz zw from zs,server time:" << nLocalTime << ",time:" << data->i64TransactTime << std::endl
                << ",seq:" << data->i64ApplSeqNum << ",price:" << data->i64Price << ",count:" << data->i64OrderQty << std::endl;
        }
        else//δ֪���ͣ���������
        {
            std::cout << "unknown type = " << pZSdata->type << " in 2009(sz zs)" << std::endl;
        }
        break;
    }
    case 3001://CFE JC
    {
        
        break;
    }
    case 3002://CFE L1
    {
        PCFFEX_FutursMarketData data = reinterpret_cast<PCFFEX_FutursMarketData>(pDataContent);
        std::cout << "CFE future,time:" << data->nTime << std::endl
            << ",status:" << data->nStatus
            << ",preclose:" << data->uPreClose << ",open:" << data->uOpen << std::endl
            << ",high:" << data->uHigh << ",low:" << data->uLow << ",match:" << data->uMatch << std::endl
            << ",volume:" << data->iVolume << ",turnover:" << data->iTurnover << std::endl
            << ",ask price:" << arrToStr<T_U32>(data->uAskPrice, sizeof(data->uAskPrice) / sizeof(T_U32)) << std::endl
            << ",ask vol:" << arrToStr<T_U32>(data->uAskVol, sizeof(data->uAskVol) / sizeof(T_U32)) << std::endl
            << ",bid price:" << arrToStr<T_U32>(data->uBidPrice, sizeof(data->uBidPrice) / sizeof(T_U32)) << std::endl
            << ",bid vol:" << arrToStr<T_U32>(data->uBidVol, sizeof(data->uBidVol) / sizeof(T_U32))
            << std::endl;
        break;
    }
    case 4001://CZCE JC
    {
        break;
    }
    case 4002://CZCE L1
    {
        PCZCE_FutursMarketData data = reinterpret_cast<PCZCE_FutursMarketData>(pDataContent);
        std::cout << "CFFEX future,time:" << data->nTime << std::endl
            << ",status:" << data->nStatus
            << ",preclose:" << data->uPreClose << ",open:" << data->uOpen << std::endl
            << ",high:" << data->uHigh << ",low:" << data->uLow << ",match:" << data->uMatch << std::endl
            << ",volume:" << data->iVolume << ",turnover:" << data->iTurnover << std::endl
            << ",ask price:" << arrToStr<T_U32>(data->uAskPrice, sizeof(data->uAskPrice) / sizeof(T_U32)) << std::endl
            << ",ask vol:" << arrToStr<T_U32>(data->uAskVol, sizeof(data->uAskVol) / sizeof(T_U32)) << std::endl
            << ",bid price:" << arrToStr<T_U32>(data->uBidPrice, sizeof(data->uBidPrice) / sizeof(T_U32)) << std::endl
            << ",bid vol:" << arrToStr<T_U32>(data->uBidVol, sizeof(data->uBidVol) / sizeof(T_U32))
            << std::endl;
        break;
    }
    case 5001://DCE&&DCEOOP JC
    {
        break;
    }
    case 5002://DCE L1
    {
        PDCE_FutursMarketData data = reinterpret_cast<PDCE_FutursMarketData>(pDataContent);
         std::cout << "CFE future,time:" << data->nTime << std::endl
            << ",status:" << data->nStatus
            << ",preclose:" << data->uPreClose << ",open:" << data->uOpen << std::endl
            << ",high:" << data->uHigh << ",low:" << data->uLow << ",match:" << data->uMatch << std::endl
            << ",volume:" << data->iVolume << ",turnover:" << data->iTurnover << std::endl
            << ",ask price:" << arrToStr<T_U32>(data->uAskPrice, sizeof(data->uAskPrice) / sizeof(T_U32)) << std::endl
            << ",ask vol:" << arrToStr<T_U32>(data->uAskVol, sizeof(data->uAskVol) / sizeof(T_U32)) << std::endl
            << ",bid price:" << arrToStr<T_U32>(data->uBidPrice, sizeof(data->uBidPrice) / sizeof(T_U32)) << std::endl
            << ",bid vol:" << arrToStr<T_U32>(data->uBidVol, sizeof(data->uBidVol) / sizeof(T_U32))
            << std::endl;
        break;
    }
    case 6001://SHFE JC
    {
        break;
    }
    case 6002://SHFE L1
    {
        PSHFE_FutursMarketData data = reinterpret_cast<PSHFE_FutursMarketData>(pDataContent);
        std::cout << "DCE future,time:" << data->nTime << std::endl
            << ",status:" << data->nStatus
            << ",preclose:" << data->uPreClose << ",open:" << data->uOpen
            << ",high:" << data->uHigh << ",low:" << data->uLow << ",match:" << data->uMatch << std::endl
            << ",volume:" << data->iVolume << ",turnover:" << data->iTurnover << std::endl
            << ",ask price:" << arrToStr<T_U32>(data->uAskPrice, sizeof(data->uAskPrice) / sizeof(T_U32)) << std::endl
            << ",ask vol:" << arrToStr<T_U32>(data->uAskVol,sizeof(data->uAskVol)/sizeof(T_U32)) << std::endl
            << ",bid price:" << arrToStr<T_U32>(data->uBidPrice,sizeof(data->uBidPrice)/sizeof(T_U32)) << std::endl
            << ",bid vol:" << arrToStr<T_U32>(data->uBidVol,sizeof(data->uBidVol) / sizeof(T_U32))
            << std::endl;
        break;
    }
    case 7002://zzzs zk
    {
        PZZZS_IndexMarketData d = reinterpret_cast<PZZZS_IndexMarketData>(pDataContent);
        std::cout << "zzzs zk ,type:" << d->nRecordType << ",time:" << d->nTime << std::endl
            << "code:" << d->szIndexCode << ",indereferred:" << d->szIndexReferred << ",mk code:" << d->nMarketCode << std::endl
            << "last:" << d->iRealtimeIndex << ",open:" << d->iOpenValueOfToday << ",max:" << d->iMaximumOfDay << ",min:" << d->iMinimumOfDay << std::endl
            << "close:" << d->iCloseValueOfToday << ",last close:" << d->iCloseValueOfYesterday << ",rise:" << d->iRiseAndFall << ",(" << float(d->iRiseAndFallRange/(float)100) << "%)"<< std::endl
            << "volume:" << d->iMatchVolume << ",amount:" << d->iMatchAmount << ",rate:" << d->iExchangeRate << ",money type:" << d->nMoneyType << std::endl
            << "serial:" << d->nIndexSerial << ",close2:" << d->iCloseValueOfToday2 << ",close3:" << d->iCloseValueOfToday3
            << std::endl;
        break;
    }
    case 7003://zzzs zj
    {
        PZZZS_EtfIopv d = reinterpret_cast<PZZZS_EtfIopv>(pDataContent);
        std::cout << "zzzs zj,type:" << d->nRecordType << ",time:" << d->nTime << std::endl
            << ",standby:" << d->szStandby << ",code:" << d->szStockCode << ",name:" << d->szStockName << std::endl
            << "market:" << d->nMarketCode << ",IOPV:" << d->iIOPV
            << std::endl;
            break;
    }
    case 8001://shop jc
    {
        PSHOP_BaseInfo d = reinterpret_cast<PSHOP_BaseInfo>(pDataContent);
        std::cout << "code:" << d->sSecurityID << " " << d->sContractID << ",symbol:" << d->sContractSymbol << std::endl
            << "type:" << d->sUnderlyingType << ",optiontype:" << d->cOptionType << ",callorput:" << d->cCallOrPut << std::endl
            << "danwei:" << d->uContractMultiplierUnit << ",exe price:" << d->uExercisePrice << std::endl
            << "data start:" << d->sStartDate << ",end:" << d->sEndDate << ",exe:" << d->sExerciseDate << ",deliver:" << d->sDeliveryDate << ",expire:" << d->sExpireDate << std::endl
            << "wei ping cang:" << d->iTotalLongPosition << ",preclose:" << d->uSecurityClosePx << ",settle price:" << d->uSettlPrice << std::endl
            << ",biaodi preclose:" << d->uUnderlyingClosePx << ",sSecurityStatusFlag:" << d->sSecurityStatusFlag
            << std::endl;
        break;
    }
    case 8002://shop L1
    {
        PSHOP_MarketData data = reinterpret_cast<PSHOP_MarketData>(pDataContent);

        std::cout << "sh option,time:" << data->nDataTimestamp << std::endl
            << ",preclose:" << data->iPreSettlPrice
            << ",open:" << data->iOpenPx << ",high:" << data->iHighPx << ",low:" << data->iLowPx << ",now:" << data->iLastPx << std::endl
            << ",volume:" << data->iTotalVolumeTrade << ",value:" << data->iTotalValueTrade << std::endl
            << "bid size:" << arrToStr<T_I64>(data->iBidSize, sizeof(data->iBidSize) / sizeof(T_I64)) << std::endl
            << "bid price:" << arrToStr<T_I64>(data->iBidPx, sizeof(data->iBidPx) / sizeof(T_I64)) << std::endl
            << "offer size:" << arrToStr<T_I64>(data->iOfferSize, sizeof(data->iOfferSize) / sizeof(T_I64)) << std::endl
            << "offer px:" << arrToStr<T_I64>(data->iOfferPx, sizeof(data->iOfferPx) / sizeof(T_I64))
            << std::endl;
        break;
    }
    case 10001://hk JC
    {
        t_securitydefine *d = reinterpret_cast<t_securitydefine *>(pDataContent);

        std::cout << "hk JC,code:" << d->uSecurityCode << std::endl
            << ",market:" << std::string(d->sMarketCode, sizeof(d->sMarketCode)) << ",ISIN:" << std::string(d->sISINCode, sizeof(d->sISINCode)) << std::endl
            << "filler:" << std::string(d->sFiller1, sizeof(d->sFiller1)) << ",spread:" << std::string(d->sSpreadTableCode, sizeof(d->sSpreadTableCode))
            << ",short:" << std::string(d->sSecurityShortName, sizeof(d->sSecurityShortName)) << ",currency:" << std::string(d->sCurrencyCode, sizeof(d->sCurrencyCode)) << std::endl
            << "ft:" << arrToStr<T_U8>(d->usGCCSName, sizeof(d->usGCCSName) / sizeof(T_U8)) << ",jt:" << arrToStr<T_U8>(d->usGBName, sizeof(d->usGBName) / sizeof(T_U8)) << std::endl
            << "uLotSize:" << d->uLotSize << ",sFiller12:" << d->sFiller12 << ",preclose:" << d->iPrelosePrice << ",cVCMFlag~cFiller3" << arrToStr<char>(&(d->cVCMFlag), &(d->cFiller3) - &(d->cVCMFlag) + 1) << std::endl
            << "uListingDate:" << d->uListingDate << ",uDelistingDate:" << d->uDelistingDate << ",uMaturityDate:" << d->uMaturityDate
            << std::endl;
        break;
    }
    case 10002://hk L2
    {
        POMDMSGEX_LEVEL2 d = reinterpret_cast<POMDMSGEX_LEVEL2>(pDataContent);
        time_t rawtime = d->ltime / 1000000000;//������ת��Ϊ�� 10��9�η�
        struct tm * timeinfo;
        timeinfo = localtime(&rawtime);


        std::cout << "hk level2 ,time:" << asctime(timeinfo)
            << ",code:" << d->uSecurityCode << std::endl
            << "preclose:" << d->iPreClosePrice << ",price:" << d->iPrice << std::endl
            << "volume:" << d->ulSharesTraded << ",turnover:" << d->lTurnover << std::endl
            << ",high:" << d->iHighPrice << ",low:" << d->iLowPrice << ",last:" << d->iLastPrice << ",vwap:" << d->iVWAP << std::endl
            << "price b:" << arrToStr<T_I32>(d->iPrice_b, sizeof(d->iPrice_b) / sizeof(T_I32)) << std::endl
            << "bid price:" << arrToStr<T_U64>(d->uQuantity_b, sizeof(d->uQuantity_b) / sizeof(T_U64)) << std::endl
            << "offer size:" << arrToStr<T_I32>(d->iPrice_s, sizeof(d->iPrice_s) / sizeof(T_I32)) << std::endl
            << "offer px:" << arrToStr<T_U64>(d->uQuantity_s, sizeof(d->uQuantity_s) / sizeof(T_U64))
            << std::endl;
        break;
    }
    case 10003://hk HL HK.JPY-HKD.HL todo
    {
        OMDMSG_CURRENCERATE *d = reinterpret_cast<OMDMSG_CURRENCERATE*>(pDataContent);
        std::cout << "HK HL,1 " << d->sCurrencyCode << " = " << d->uCurrencyRate / float(10000) << "HKD"
            << std::endl;
        break;
    }
    case 10004://hk level1
    {
        POMDMSGEX_LEVEL1 d = reinterpret_cast<POMDMSGEX_LEVEL1>(pDataContent);
        std::cout << "hk level1 ,time:" << d->ltime << std::endl
            << ",code:" << d->uSecurityCode << std::endl
            << "preclose:" << d->iPreClosePrice << ",price:" << d->iPrice << std::endl
            << "volume:" << d->ulSharesTraded << ",turnover:" << d->lTurnover << std::endl
            << ",high:" << d->iHighPrice << ",low:" << d->iLowPrice << ",last:" << d->iLastPrice << ",vwap:" << d->iVWAP << std::endl
            << "price b:" << arrToStr<T_I32>(d->iPrice_b, sizeof(d->iPrice_b) / sizeof(T_I32)) << std::endl
            << "bid price:" << arrToStr<T_U64>(d->uQuantity_b, sizeof(d->uQuantity_b) / sizeof(T_U64)) << std::endl
            << "offer size:" << arrToStr<T_I32>(d->iPrice_s, sizeof(d->iPrice_s) / sizeof(T_I32)) << std::endl
            << "offer px:" << arrToStr<T_U64>(d->uQuantity_s, sizeof(d->uQuantity_s) / sizeof(T_U64))
            << std::endl;
        break;
    }
    case 10005:
    {
        OMDMSG_INDEXDATA* d = reinterpret_cast<OMDMSG_INDEXDATA*>(pDataContent);
        std::cout << "recv size:" << ptag->MsgDataSize << ",stuct size:" << sizeof(OMDMSG_INDEXDATA) << std::endl;
        std::cout << d->nActionDay << std::endl;
    }
    case 10010://hk sp
    {
        t_closeprice *d = reinterpret_cast<t_closeprice*>(pDataContent);
        std::cout << "HK SP ,code:" << d->uSecurityCode << std::endl
            << "price:" << d->iPrice << ",uNumberOfTrades:" << d->uNumberOfTrades
            << std::endl;
        break;
    }
    case 10011://hk JD
    {
        POMDMSGEX_BROKERQUEUE d = reinterpret_cast<POMDMSGEX_BROKERQUEUE>(pDataContent);
        std::cout << "hk JD " << std::endl
            << ",code:" << d->uSecurityCode << std::endl
            << "ask time:" << d->nAskTime << " " << d->nAskBrokers << ",bid time:" << d->nBidTime << " " << d->nBidBrokers << std::endl
            << "ask broker:" << arrToStr<T_U16>(d->usAskBroker, sizeof(d->usAskBroker) / sizeof(T_U16)) << std::endl
            << "ask price:" << arrToStr<T_U8>(d->ucAskPriceLevel, sizeof(d->ucAskPriceLevel) / sizeof(T_U8)) << std::endl
            << "bid broker:" << arrToStr<T_U16>(d->usBidBroker, sizeof(d->usBidBroker) / sizeof(T_U16)) << std::endl
            << "bid price:" << arrToStr<T_U8>(d->ucBidPriceLevel, sizeof(d->ucBidPriceLevel) / sizeof(T_U8))
            << std::endl;
        break;
    }
    case 11001://szop JC
    {
        break;
    }
    case 11002://szop L1
    {
        //PSZOP_MARKETDATA d = reinterpret_cast<PSZOP_MARKETDATA>(pDataContent);
        break;
    }
    case 12001://sh hk L1
    {
        PSHHK_StockMarketData d = reinterpret_cast<PSHHK_StockMarketData>(pDataContent);
        std::cout << "sh hk L1,time:" << d->nTime << std::endl
            << "pre close:" << d->iPrelosePrice << ",normianl:" << d->iNorminalPx << std::endl
            << "high:" << d->iHighPx << ",low:" << d->iLowPx << ",last:" << d->iLastPx << std::endl
            << "shares:" << d->ulSharesTraded << ",turnover:" << d->lTurnover << std::endl << ",status:" << d->cTradingStatus
            << "iPrice_b:" << arrToStr<T_I32>(d->iPrice_b, sizeof(d->iPrice_b) / sizeof(T_I32)) << std::endl
            << "ulQuantity_b:" << arrToStr<T_U64>(d->ulQuantity_b, sizeof(d->ulQuantity_b) / sizeof(T_U64)) << std::endl
            << "iPrice_s:" << arrToStr<T_I32>(d->iPrice_s, sizeof(d->iPrice_s) / sizeof(T_I32)) << std::endl
            << "ulQuantity_s:" << arrToStr<T_U64>(d->ulQuantity_s, sizeof(d->ulQuantity_s) / sizeof(T_U64))
            << std::endl;
        break;
    }
    case 13001://sz hk L1
    {
        PSZHK_StockMarketData d = reinterpret_cast<PSZHK_StockMarketData>(pDataContent);
        std::cout << "sz hk L1,time:" << d->nTime << std::endl
            << "pre close:" << d->iPrelosePrice << ",normianl:" << d->iNorminalPx << std::endl
            << "high:" << d->iHighPx << ",low:" << d->iLowPx << ",last:" << d->iLastPx << std::endl
            << "shares:" << d->ulSharesTraded << ",turnover:" << d->lTurnover << std::endl << ",status:" << arrToStr<char>(d->sTradingPhraseCode, sizeof(d->sTradingPhraseCode) / sizeof(char)) << std::endl
            << "iPrice_b:" << arrToStr<T_I32>(d->iPrice_b, sizeof(d->iPrice_b) / sizeof(T_I32)) << std::endl
            << "ulQuantity_b:" << arrToStr<T_U64>(d->ulQuantity_b, sizeof(d->ulQuantity_b) / sizeof(T_U64)) << std::endl
            << "iPrice_s:" << arrToStr<T_I32>(d->iPrice_s, sizeof(d->iPrice_s) / sizeof(T_I32)) << std::endl
            << "ulQuantity_s:" << arrToStr<T_U64>(d->ulQuantity_s, sizeof(d->ulQuantity_s) / sizeof(T_U64)) << std::endl
            << "h limit:" << d->iHighLimited << ",l limit:" << d->iLowLimited << ",complex start:" << d->lComplexEventStartTime << ",end:" << d->lComplexEventEndTime
            << std::endl;
        break;
    }
    case 14001://INE JC todo
    {
        break;
    }
    case 14002://INE L1
    {
        PINE_FutursMarketData d = reinterpret_cast<PINE_FutursMarketData>(pDataContent);
        std::cout << "ine L1,time:" << d->nTime << ",status:" << d->nStatus << std::endl
            << "preinterest:" << d->iPreOpenInterest << ",preclose:" << d->uPreClose << ",settleprice:" << d->uSettlePrice << std::endl
            << "open:" << d->uOpen << ",high:" << d->uHigh << ",low:" << d->uLow << ",match:" << d->uMatch << std::endl
            << "volume:" << d->iVolume << ",turnover:" << d->iTurnover << ",openinterest:" << d->iOpenInterest << ",close:" << d->uClose << ",settle:" << d->uSettlePrice << std::endl
            << "h limit:" << d->uHighLimited << ",low limit:" << d->uLowLimited << std::endl
            << ",ask price:" << arrToStr<T_U32>(d->uAskPrice, sizeof(d->uAskPrice) / sizeof(T_U32)) << std::endl
            << ",ask vol:" << arrToStr<T_U32>(d->uAskVol, sizeof(d->uAskVol) / sizeof(T_U32)) << std::endl
            << ",bid price:" << arrToStr<T_U32>(d->uBidPrice, sizeof(d->uBidPrice) / sizeof(T_U32)) << std::endl
            << ",bid vol:" << arrToStr<T_U32>(d->uBidVol, sizeof(d->uBidVol) / sizeof(T_U32))
            << std::endl;
        break;
    }
    case 15001://PT ZK
    {
        //PNQH_StockIndex d = reinterpret_cast<PNQH_StockIndex>(pDataContent);
        break;
    }
    case 15002://PT L1
    {
        PNQ_StockMarketData d = reinterpret_cast<PNQ_StockMarketData>(pDataContent);
        std::cout << "PT L1 time:" << d->nTime << std::endl
            << "preclose:" << d->uPreClose << ",open:" << d->uOpen << ",high:" << d->uHigh << ",low:" << d->uLow << ",match:" << d->uMatch << std::endl
            << "bishu:" << d->uNumTrades << ",volume:" << d->iVolume << ",turnover:" <<  d->iTurnover << std::endl
            << "h limit:" << d->uHighLimited << ",l limit:" << d->uLowLimited << ",sy1:" << d->nSyl1 << ",sy2:" << d->nSyl2 << std::endl
            << "sd2:" << d->nSD2 << ",pos:" << d->iPosition
            << ",ask price:" << arrToStr<T_U32>(d->uAskPrice, sizeof(d->uAskPrice) / sizeof(T_U32)) << std::endl
            << ",ask vol:" << arrToStr<T_U32>(d->uAskVol, sizeof(d->uAskVol) / sizeof(T_U32)) << std::endl
            << ",bid price:" << arrToStr<T_U32>(d->uBidPrice, sizeof(d->uBidPrice) / sizeof(T_U32)) << std::endl
            << ",bid vol:" << arrToStr<T_U32>(d->uBidVol, sizeof(d->uBidVol) / sizeof(T_U32))
            << std::endl;
        break;
    }
    default:
    {
        std::cout << "unknow type error xx ,type=" << ptag->MsgType << std::endl;
        break;
    }
    }//end switch
    std::cout << "\n\n\n\n";
}

static void __stdcall OnNotifyMsg(TPKG_SIP* pPkg, CBPARAM pParam) {
    SipV2UITest* pcls = (SipV2UITest*)pParam;
    if (CPKG_LOCAL_ERR == pPkg->PkgCode) // ���ش���
    {
        TPKG_SIP_SST* p = (TPKG_SIP_SST*)pPkg;
        if (p->ErrCode == SIPE_DISCONNECT) // ���ӶϿ�
        {
            printf("%d:OnNotify:%s,%s\n",__LINE__, GetErrDes(p->ErrCode), p->Des);
            std::cout << "finish not reconnect";
            //reConnect(pcls);
        }
        else if (p->ErrCode == SIPE_ASYNCONNECTOK)
        {
            printf("%d:OnNotify: SIPE_ASYNCONNECTOK...\n",__LINE__);
            if (g_iReconnectTime != RECONNECT_TIME)
            {
                g_iReconnectTime = RECONNECT_TIME;//�ָ��������
                printf("reset g_iReconnectTime to %d\n", RECONNECT_TIME);
            }
            pcls->setSubscribeAble();//�첽���ӳɹ�����ܿ�ʼ����
            if (strchr(g_subTags[0].sTag,'.') != NULL)//�Զ�����ʱ���ָ����Ķ��Ĵ���
            {
                //std::this_thread::sleep_for(std::chrono::seconds(2));;
                printf("sleep and reconnect first code:%s all count:%d\n", g_subTags[0].sTag,g_SubTagCount);
                pcls->UIUnSubscribeAll();
                SIPRET rt = pcls->UISubscribeTags(&g_subTags[0], g_SubTagCount);
                if (rt)
                {
                    std::cout << "sub faild." << rt << std::endl;
                }
            }
        }
        else if (p->ErrCode == SIPE_ASYNCONNECTERR)
            printf("OnNotify: SIPE_ASYNCONNECTERR\n");
        else if (p->ErrCode == SIPE_CONSVRFAIL)
        {
            printf("%d:OnNotify:SIPE_CONSVRFAIL,Des:%s\n",__LINE__, p->Des);
            std::cout << "finish not reconnect";
            //reConnect(pcls);
        }
        else
            printf("%d:OnNotify:%s,%s\n",__LINE__, GetErrDes(p->ErrCode), p->Des);

    }
    else if (CPKG_SVRPUTMSG == pPkg->PkgCode) //����
    {
        pcls->UIParseTagMsgs((TPKG_SIP_TAGMSGS*)pPkg, DoMsg, pcls);
    }
    else if (CPKG_SSCTAGERRNOTIFY == pPkg->PkgCode) //���ı�ǩ����
    {
        TPKG_SIP_TAGERR* p = (TPKG_SIP_TAGERR*)pPkg;
        T_U16 i;
        for (i = 0; i < p->TagNum; i++)
        {
            printf("OnNotify:Tag = %s,errcode = %d,errdes = %s\n", p->TagErr[i].TagCode, p->TagErr[i].Errcode, GetErrDes(p->TagErr[i].Errcode));
        }
    }
    else
        printf("OnNotify PkgCode = %d,PkgSize = %d\n", pPkg->PkgCode, pPkg->PkgSize);
}


std::string safecode(const std::string& code)
{
    std::vector<std::string> vtmp = sepstr(code, ".");
    if (vtmp.size() != 3) return code;
    std::string ret = to_upper(vtmp[0]) + "." + vtmp[1] + "." + to_upper(vtmp[2]);
    return ret;
}

void PrtLine()
{
    printf("----------------------------------------------------\n");
}

void help(bool clear = true)
{

    printf("help          :help or h\n");
    printf("exit/ver      :exit/ver\n");
    printf("set           :set ip [port user pass ]\n");
    printf("clear         :clear/cls/stop\n");
    printf("view          :view sh.600004.L2 sh.600600.zc\n");
    printf("grep          :grep key\n");
    printf("code demo     :SZ.000002.L2/ZC/ZW/WD/L1 \n");
    printf("code demo     :SH.600600.L2/ZC/WD  SHOP.10001234.L1\n");
    printf("code demo     :SHFE.rb1810.L1  DCE.m1809.L1 CFE.IF1809.L1 CZCE.AP901.L1 INE.sc1809.L1 PT.831550.L1 ZZZS.000001.ZK\n");
    printf("code demo     :SZHK/SHHK.00700.L1 HK.00700.L2\n");

    PrtLine();
}


int main(int argc, char* argv[]) 
{
    SipV2UITest* test = new SipV2UITest("127.0.0.1", 10052, 0, "jytest","admin", LOGIN_NR, false);

    help(false);
    std::string input;
    if (argc > 1)
    {
        for (int i = 1; i < argc; i++)
        {
            input += std::string(argv[i]) + " ";
        }
        std::cout << "use command param:[" << input << "]" << std::endl;
    }

    while( std::getline(std::cin,input))
    {
        if (input == "vv")
        {
            input = "set 172.24.151.179";
            std::cout << input << std::endl;
        }

        if (input.empty()) continue;
        std::vector<std::string> vIn = sepstr(input, " ");
        std::string sCommand = vIn[0];
        if (sCommand == "exit" || sCommand == "quit")
        {
            g_bLogThreadTerminal = true;
            break;
        }
        else if (sCommand == "ver" || sCommand == "version")
        {
            std::cout << "ver:" << g_sCodeUpdateVersion << std::endl;
        }
        else if (sCommand == "cls" || sCommand == "clear" || sCommand == "stop")
        {
            test->UIUnSubscribeAll();
        }
        else if (sCommand == "set")
        {
            std::string tmpIp = (vIn.size() >= 2) ? vIn[1] : "127.0.0.1";
            std::string strPort = (vIn.size() >= 3) ? vIn[2] : "10052";
            int tmpPort = 0;
            for (int i = 0; i < strPort.length(); i++)
            {
                tmpPort = tmpPort * 10 + strPort.at(i) - '0';
            }

            std::string tmpUser = (vIn.size() >= 4) ? vIn[3] : "jytest";
            std::string tmpPass = (vIn.size() >= 5) ? vIn[4] : "admin";
            test->setConnectInfo(tmpIp, tmpPort, tmpUser, tmpPass);
            std::cout << "reconnect to :" << tmpIp << ":" << tmpPort << " " << tmpUser << " " << tmpPass << std::endl;

            if (0 != test->Start())
            {
                std::cout << "ui start faild." << std::endl;
                return -1;
            }
        }
        else if (sCommand == "grep")
        {
            g_sGrepKey = vIn.size() >= 2 ?vIn[1] :"";
            std::cout << "grep key:" << g_sGrepKey << std::endl;
        }
        else if (sCommand == "view" )
        {
            g_bOpenDataLogger = false;
            help();
            memset(g_subTags, 0, sizeof(g_subTags));
            for (unsigned int j = 1; j < vIn.size(); j++)
            {
                std::string sCode = safecode(vIn[j]);
                memcpy(g_subTags[j - 1].sTag,sCode.c_str(),sCode.length());
                std::cout << "<" << j << "> sub:" << sCode << std::endl;
            }

            test->UIUnSubscribeAll();
            g_SubTagCount = vIn.size() - 1;
            SIPRET rt = test->UISubscribeTags(&g_subTags[0], g_SubTagCount);
            if (rt)
            {
                std::cout << "sub faild." << rt << std::endl;
            }
        }
        else
        {
            help();
        }

    }//end while

    test->UIUnSubscribeAll();
    test->Stop();

    return 0;
}

