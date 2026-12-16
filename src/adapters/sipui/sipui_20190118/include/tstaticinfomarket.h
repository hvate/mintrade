
#ifndef _T_JTZX_MARKET_
#define _T_JTZX_MARKET_

#pragma warning (disable : 4996 4200)
#include "tdef.h"
// 市场编号定义                                                          */

#define JTZX                  16     //静态资讯



//*****************************************************************************************
//以上服务数据ID保留与原系统兼容，以下服务ID针对每个市场分开定义

//-----------------------------------静态资讯--------------------------------------
#define ID_JTZX_COMPASHAREINFO        0x00  //上市公司概况(t_JTZX_CompAShareInfo)
#define ID_JTZX_HOLDERINFO            0x01  //股东信息(t_JTZX_HolderInfo)
#define ID_JTZX_FININDEX              0x02  //财务指标(t_JTZX_FinIndex)
#define ID_JTZX_MAINBUSINESS          0x03  //主营构成(t_JTZX_MainBusiness)
#define ID_JTZX_ANNOUNCEMENT          0x04  //近期公告(t_JTZX_Announcement)
#define ID_JTZX_RANKLIST              0x05  //龙虎榜(t_JTZX_Ranklist)
#define ID_JTZX_BLOCKTRADE            0x06  //大宗交易(t_JTZX_BlockTrade)
#define ID_JTZX_MARGINTRADE           0x07  //融资融券(t_JTZX_MarginTrade)

#pragma pack(push,1)
// 1.1 上市公司概况
struct t_JTZX_CompAShareInfo {
  char sFullName[101];                  //公司名称
  char sEnglishName[101];               //公司英文名称
  char sShortName[51];                  //证劵简称
  char sUsedName[401];                  //曾用名
  char sExchange[41];                   //交易所
  char sListingBoard[11];               //上市板
  char sLaunchDate[9];                  //上市日期
  char sIndstyClass[51];                //所属行业
  T_I64 iTotalCapital;                  //当日总股本
  T_I64 iFlowCapitalA;                  //当日流通A股股本
  T_I64 iTotalValue;                    //当日总市值
  T_I64 iFlowValue;                     //当日流通A股市值
  T_I64 iClosePrice;                    //当日收盘价
  char sTradeDate[9];                   //更新日期
  char sLegalRepresentative[39];        //法人代表
  char sGeneralManager[39];             //总经理
  char sBoardSecretary[501];            //董秘
  T_I64 iRegisteredCapital;             //注册资本
  char	sRegion[21];                    //属地
  char sAddress[81];                    //注册地址
  char sOffice[81];                     //办公地址
  char sZipCode[11];                    //邮编
  char sPhone[51];                      //办公电话
  char sFax[51];                        //传真
  char sWebsite[81];                    //主页
  char sEmail[81];                      //电子邮箱
  char sCompPortfolio[2001];            //简介
  char sCompType[2001];                 //经营范围
  char sPrimaryPro[1001];               //主营业务项目
};

//1.2 股东信息
typedef struct t_JTZX_HolderDetail {
  char sShareholderName[101];          //股东名称
  T_I64 iShareQty;                     //持股数量（万股）
  T_I64 iTransactQty;                  //持股变化(万股)
  T_U32 uHolderPct;                    //占总股本比例(%)
  char sHolderCatgy[41];               //股份类型
} HolderDetail;

typedef struct t_JTZX_HolderInfo {
  char sEndDate[9];                     //更新日期
  T_U32 uHolderQty;				          		//股东数量
  HolderDetail sHolderDetail[50];	    	//股东信息明细
} HolderInfo;

//1.3 财务指标
struct t_JTZX_FinIndex {
  char sReportPeriod[9];             //报告期 
  T_I64 iNetAssetPSBasic;            //基本每股收益(元，扣除后)
  T_I64 iNetAssetPSDiluted;          //摊薄每股收益(元)
  T_I64 iNetCapitalPS;               //每股净资产(元)
  T_I64 iCapitalReserves;            //资本公积金(元)
  T_I64 iCapitalStock;               //股本(元)
  T_I64 iFundPS;                     //每股资本公积金(元)
  T_I64 iUndustributedPS;            //每股未分配利润(元)
  T_I64 iOperatingCashFlowPS;        //每股经营现金流(元) 
  T_I64 iOperatingRevenue;           //营业收入(元) 
  T_I64 iNetProfit;                  //净利润(元) 不包含少数股东权益
  T_U32 uGrossProfitMargin;          //销售毛利率(%)
  T_I64 iOperatingProfit;            //营业利润
  T_I64 iNetProfitIncl;              //净利润(元) 包含少数股东权益
  T_U32 uOperatingMargin;            //营业利润率(%)
  T_U32 uNetProfitMargin;            //销售净利润率(%)
  T_U32 uReturnOnEquity;             //净资产收益率(%)
  T_U32 uRoeWeighted;                //加权净资产收益率(%)
  T_U32 uRoeDiluted;                 //摊薄净资产收益率(%)
}; 

//1.4 主营构成
typedef struct t_JTZX_BusinessDetail {
  char sBusinessType[101];             //项目类别
  char sBusinessItem[101];             //主营业务项目
  T_I64 iBusinessIncome;               //营业收入(万元)
  T_I64 iBusinessTotIncome;            //营业总收入(万元)
  T_U32 uIncomePct;                    //收入比例(%)
  T_I64 uBusinessCost;                 //营业成本(万元)
  T_I64 uBusinessProfit;               //营业利润(万元)
  T_U32 uGrossMargin;                  //毛利率(%)
} BusinessDetl;

struct t_JTZX_MainBusiness {
  char sReportPeriod[9];               //报告日期
  char sIndstyClass[51];               //行业分类
  char sBusinessScope[2001];           //经营范围
  T_U32 iBusinessQty;                  //业务数量
  BusinessDetl sBusinessInfo[25];      //业务明细
};

// 1.5 近期公告
struct t_JTZX_Announcement {
  char sAnnDT[9];	                     //公告日期
  char sTitle[101];                    //标题
  char sAbstract[4001];	               //摘要
};
// 1.6 龙虎榜
typedef struct t_JTZX_StrangeData {
  char sTraderName[201];	            //营业部名称
  T_I64	iBuyAmount;	                  //买入金额(元)
  T_U32	uBuyRatio;                    //买入占比(%)
  T_I64	iSellAmount;	                //卖出金额(元)
  T_U32	uSellRatio;                   //卖出占比(%)
  T_I64	iNetAmount;                   //买卖净额(元)
  T_I64	iSumBuyAmount;                //买入总计(元)
  T_I64	iSumSellAmount;               //卖出总计(元)
  T_I64	iSumNetAmount;	              //买卖净差(元)
} StrgData;

struct t_JTZX_Ranklist {
  char sTradeDate[9];                 //交易日期
  T_I64	iStrangeAmount;	              //总成交金额(元)
  char	sStrangeType[101];	          //异动类型
  T_U32 iStrangeQty;                  //异动数量
  StrgData sStrangeInfo[10];          //异动明细
};
// 1.7 大宗交易
struct t_JTZX_BlockTrade {
  char sTradeDate[9];                     //日期
  T_U32 uPrice;                           //成交价(元)
  T_I64 iAmount;                          //成交金额(元)
  T_I64 iVolume;                          //成交量(股)
  char sBuyerBranch[201];                 //买入营业部
  char sSellerBranch[201];                //卖出营业部
};
// 1.8 融资融券
struct t_JTZX_MarginTrade {
  char	sTradeDate[9]; 	                  //交易日期
  T_I64	iTradingBalance; 	                //融资余额(元)
  T_I64	iPurchWithBorrowMoney;          	//融资买入额(元)
  T_I64	iSecLendingBalance; 	            //融券余额(元)
  T_I64	iSalesOfBorrowedSec;             	//融券卖出量(股)
  T_I64	iMarginTradeBalance;            	//融资融券余额(元)

};

#pragma pack(pop)
#endif // _T_JTZX_MARKET_

