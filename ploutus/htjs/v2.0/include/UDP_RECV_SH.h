#ifndef _UDP_RECV_SH_H_
#define _UDP_RECV_SH_H_
  
  
/**** some declaration or so *****/  
  
   
#ifdef  __cplusplus  
extern "C"  { 
#endif  /* end of __cplusplus */ 

typedef struct SHFEQuotDataTag
{
	char            InstrumentID[31]; // 合约编码
	char            fill1;            // 1字节填充
	char            UpdateTime[8];    // 更新时间
	char            ActionDay[8];    // 行情产生日期
	int             UpdateMillisec;   // 更新毫秒
	int             Volume;           // 成交量
	double          LastPrice;        // 最新价
	double          Turnover;         // 成交金额
	double          OpenInterest;     // 持仓量
	double          BidPrice1;        // 买一价
	double          AskPrice1;        // 卖一价
	int             BidVolume1;       // 买一量
	int             AskVolume1;       // 卖一量
} SHFEQuotDataT;

typedef void (*MCSubscribeCallback)(SHFEQuotDataT* pData);

int MCSubscribe(const char *if_addr, MCSubscribeCallback user_callback);
#ifdef __cplusplus
}
#endif
#endif
