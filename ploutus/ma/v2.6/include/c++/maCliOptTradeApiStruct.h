//----------------------------------------------------------------------------
// 版权声明：本程序模块属于金证微内核架构平台(KMAP)的一部分
//           金证科技股份有限公司  版权所有
//
// 文件名称：maCliOptTradeApiStruct.h
// 模块名称：股票期权交易API C++ Class
// 模块描述：
// 开发作者：何万刚
// 创建日期：2012-12-23
// 模块版本：001.000.000
//----------------------------------------------------------------------------
// 修改日期      版本          作者            备注
//----------------------------------------------------------------------------
// 2012-12-23    1.0          何万刚          初创
//----------------------------------------------------------------------------
#if !defined(__MA_CLI_OPT_TRADE_API_STRUCT_H__)
#define __MA_CLI_OPT_TRADE_API_STRUCT_H__

#include "maCliTradeApi.h"

BGN_NAMESPACE_MACLI


//-------------------------------10314001:用户登录------------------------------------
struct MATRADEAPI CReqOptUserLoginField
{
  char          szAcctType[2 + 1];          // 账户类型 'U':客户代码 'Z':资产账户
  char          szAcctId[32 + 1];           // 账户标识
  char          chUseScope;                 // 使用范围 '4':期权交易密码
  char          chAuthType;                 // 认证类型 '0':密码
  char          szAuthData[256 + 1];        // 认证数据(明文)
  char          chEncryptType;              // 加密方式 ‘0’:金证KBSS系统加密 ‘1’:金证Win版集中交易加密 ‘2’:金证Unix版集中交易加密 ‘3’:外部重加密 ‘4’ : 外部加密
  char          szEncryptKey[32 + 1];       // 加密因子
};

struct MATRADEAPI CRspOptUserLoginField
{
  LONGLONG      llCustCode;                 // 客户代码
  LONGLONG      llCuacctCode;               // 资产账户
  char          chStkex;                    // 交易市场
  char          szStkbd[2 + 1];             // 交易板块
  char          szTrdacct[10 + 1];          // 证券账户
  char          szSubacctCode[8+1];			// 证券账户子编码   2015/8/5
  char          szOptTrdacct[18+1];			// 期权合约账户		2015/8/5
  int           iIntOrg;                    // 内部机构
  char          chTrdacctStatus;            // 账户状态
  char          szStkpbu[8 + 1];            // 交易单元
  char          szAcctType[2 + 1];          // 账户类型 'U':客户代码 'Z':资产账户
  char          szAcctId[32 + 1];           // 账户标识
  char          szTrdacctName[32 + 1];      // 账户名称
  char          szSession[128 + 1];         // 会话凭证
};

//-------------------------------10311001:期权基础信息查询------------------------------------
struct MATRADEAPI CReqOptBaseInfoField
{
  char          szStkbd[2 + 1];             // 交易板块
  char          szOptNum[32 + 1];           // 合约编码
  char          szOptUndlCode[8 + 1];       // 标的证券代码
  char          chOptType;                  // 合约类型
  char          chIsRemind;                 // 附加提醒标志 1-返回提醒信息标签；非1-不返回（用于委托时进行提醒）
  char          chQueryFlag;                // 查询方向
  char          szQryPos[32 + 1];           // 定位串
  int           iQryNum;                    // 查询行数
};

struct MATRADEAPI CRspOptBaseInfoField
{
  char          chStkex;                    // 交易市场 字典[STKEX]
  char          szStkbd[2 + 1];             // 账户标识 字典[STKBD]
  char          szOptNum[16 + 1];           // 合约编码
  char          szOptCode[32 + 1];          // 合约代码
  char          szOptName[32 + 1];          // 合约简称
  char          chOptType;                  // 合约类型
  char          szOptUndlCode[8 + 1];       // 标的证券代码
  char          szOptUndlName[16 + 1];      // 标的证券名称
  char          chOptUndlCls;               // 标的证券类别 字典[STK_CLS]
  char          chOptExeType;               // 履行方式
  LONGLONG      llOptUnit;                  // 合约单位
  char          szExepcisePrice[11 + 1];    // 行权价
  int           iStartDate;                 // 首个交易日
  int           iEndDate;                   // 最后交易日
  int           iExeRciseDate;              // 期权行权日
  int           iExpireDate;                // 期权到期日
  char          chUpdVersion;               // 合约版本号
  LONGLONG      llLeavesQty;                // 未平仓合约数
  char          szPreClosePx[11 + 1];       // 昨日收盘价
  char          szPreSettPrice[11 + 1];     // 昨日结算价
  char          szUndlClsPrice[11 + 1];     // 标的券前收盘
  char          chPriceLmtType;             // 涨跌幅限制类型
  char          szOptUplmtPrice[11 + 1];    // 涨停价格
  char          szOptLwlmtPrice[11 + 1];    // 跌停价格
  char          szMarginUnit[21 + 1];       // 单位保证金
  char          szMarginRatio1[11 + 1];     // 保证金计算比例参数一
  char          szMarginRatio2[11 + 1];     // 保证金计算比例参数二
  LONGLONG      llOptLotSize;               // 整手数
  LONGLONG      llOptLbuplmtQty;            // 限价买单笔申报上限
  LONGLONG      llOptLsuplmtQty;            // 限价卖单笔申报上限
  LONGLONG      llOptLlwlmtQty;             // 限价单笔申报下限
  LONGLONG      llOptMbuplmtQty;            // 市价买单笔申报上限
  LONGLONG      llOptMsuplmtQty;            // 市价卖单笔申报上限
  LONGLONG      llOptMlwlmtQty;             // 市价单笔申报下限
  char          chOpenFlag;                 // 开仓标志
  char          chSuspendedFlag;            // 停牌标志 0:正常 1:临时停牌 2:长期停牌
  char          chExpireFlag;               // 到期日标志
  char          chAdjustFlag;               // 调整标志
  char          chOptStatus;                // 合约状态
  char          chCombFlag;			//2015/8/3添加 合约组合标志位
  int           iAutoSplitDate;		//2015/8/3添加 组合策略到期解除日
  int           iUpdDate;                   // 更新日期
  int           iDeliveryDate;              // 行权交割日
};

//-------------------------------10312001:个股期权委托申报------------------------------------
struct MATRADEAPI CReqOptOrderField
{
  LONGLONG      llCustCode;                 // 客户代码
  LONGLONG      llCuacctCode;               // 资产账户
  int           iIntOrg;                    // 内部机构
  char          szStkbd[2 + 1];             // 交易板块 字典[STKBD]
  char          szTrdacct[10 + 1];          // 证券账户
  char          szOptNum[16 + 1];           // 合约编码
  char          szOrderPrice[11 + 1];       // 委托价格 CPRICE4 单位：元，精确到0.1厘
  LONGLONG      llOrderQty;                 // 委托数量
  int           iStkBiz;                    // 证券业务 字典[STK_BIZ]
  int           iStkBizAction;              // 证券业务行为 字典[STK_BIZ_ACTION]
  char          szStkpbu[8 + 1];            // 交易单元
  int           iOrderBsn;                  // 委托批号
  char          szClientInfo[256 + 1];      // 终端信息 包括硬盘号\CPU\机器名等
  char          chSecurityLevel;            // 安全手段 0:无安全 1:校验票据 2:校验密码
  char          szSecurityInfo[256 + 1];    // 安全手段为校验票据则需填写票据,安全手段为密码则需填写交易密码密文
  char          szOrderIdEx[64 + 1];        // 此序号为外部传入，期权系统不做任何处理
  char			chEncryptType;	     //2015/8/3添加 加密方式
  char			szEncryptKey[32+1];	//2015/8/3添加  加密因子
};

struct MATRADEAPI CRspOptOrderField
{
  int           iOrderBsn;                  // 委托批号
  char          szOrderId[10 + 1];          // 合同序号
  LONGLONG      llCuacctCode;               // 资产账户
  char          szOrderPrice[11 + 1];       // 委托价格 CPRICE4
  LONGLONG      llOrderQty;                 // 委托数量
  char          szOrderAmt[21 + 1];			// 委托金额
  char          szOrderFrzAmt[21 + 1];      // 委托冻结金额
  char          szStkpbu[8 + 1];            // 交易单元
  char          szStkbd[2 + 1];             // 交易板块 字典[STKBD]
  char          szTrdacct[10 + 1];          // 证券账户
  char          szSubacctCode[8 + 1];       // 证券账户子编码
  char          szOptTrdacct[18+1];	 //2015/8/3添加期权合约账户 
  char          szOptNum[16 + 1];           // 合约编码
  char          szOptCode[32 + 1];          // 合约代码
  char          szOptName[32 + 1];          // 合约简称
  char          szOptUndlCode[8 + 1];       // 标的证券代码
  char          szOptUndlName[16 + 1];      // 标的证券名称
  int			iStkBiz;					// 证券业务
  int			iStkBizAction;				// 证券业务行为
  char          szOrderIdEx[64 + 1];        // 外部合同序号
};

//-------------------------------10312002=>10310502:个股期权委托撤单------------------------------------
struct MATRADEAPI CReqOptCancelOrderField
{
  LONGLONG      llCuacctCode;               // 资产账户
  int           iIntOrg;                    // 内部机构
  char          szStkbd[2 + 1];             // 交易板块
  char          szOrderId[10 + 1];          // 合同序号
  int           iOrderBsn;                  // 委托批号
  char          szClientInfo[256 + 1];      // 客户端信息 包括硬盘号\CPU\机器名等
  char          szOrderIdEx[64 + 1];        // 外部合同序号 此序号为外部传入，期权系统不做任何处理
};

struct MATRADEAPI CRspOptCancelOrderField
{
  int           iOrderBsn;                  // 委托批号
  char          szOrderId[10 + 1];          // 合同序号
  LONGLONG      llCuacctCode;               // 资产账户
  char          szOrderPrice[11 + 1];       // 委托价格
  LONGLONG      llOrderQty;                 // 委托数量
  char          szOrderAmt[21 + 1];         // 委托金额
  char          szOrderFrzAmt[21 + 1];      // 委托冻结金额
  char          szStkpbu[8 + 1];            // 交易单元
  char          szStkbd[2 + 1];             // 交易板块
  char          szTrdacct[10 + 1];          // 证券账户
  char          szSubacctCode[8 + 1];       // 证券账户子编码
  char			szOptTrdacct[18+1];	//2015/8/3 期权合约账户
  char          szStkCode[32 + 1];          // 证券代码
  char          szStkName[32 + 1];          // 证券名称
  int			iStkBiz;					// 证券业务
  int			iStkBizAction;				// 证券业务行为
  char          chCancelStatus;             // 内部撤单标志 1:内部撤单 非1:普通撤单
  char          szOrderIdEx[64 + 1];        // 外部合同序号
};

//-------------------------------10312008:个股期权标的证券锁定解锁------------------------------------
struct MATRADEAPI CReqOptUndlStkLockField
{
  LONGLONG      llCustCode;                 // 客户代码
  LONGLONG      llCuacctCode;               // 资产账户
  int           iIntOrg;                    // 内部机构
  char          szStkbd[2 + 1];             // 交易板块
  char          szTrdacct[10 + 1];          // 证券账户
  char          szStkCode[8 + 1];           // 证券代码
  LONGLONG      llOrderQty;                 // 委托数量
  int           iStkBiz;                    // 证券业务 字典[STK_BIZ]
  int           iStkBizAction;              // 证券业务行为 字典[STK_BIZ_ACTION]
  char          szStkpbu[8 + 1];            // 交易单元
  int           iOrderBsn;                  // 委托批号
  char          szClientInfo[256 + 1];      // 终端信息 包括硬盘号\CPU\机器名等
  char          chSecurityLevel;            // 安全手段 0:无安全 1:校验票据 2:校验密码
  char          szSecurityInfo[256 + 1];    // 安全手段为校验票据则需填写票据,安全手段为密码则需填写交易密码密文
  char          szOrderIdEx[64 + 1];        // 此序号为外部传入，期权系统不做任何处理
  char			chEncryptType;	     //2015/8/3添加 加密方式
  char			szEncryptKey[32+1];	//2015/8/3添加  加密因子
};

struct MATRADEAPI CRspOptUndlStkLockField
{
  int           iOrderBsn;                  // 委托批号
  char          szOrderId[10 + 1];          // 合同序号
  LONGLONG      llCuacctCode;               // 资产账户
  LONGLONG      llOrderQty;                 // 委托数量
  char          szStkpbu[8 + 1];            // 交易单元
  char          szStkbd[2 + 1];             // 交易板块 字典[STKBD]
  char          szTrdacct[10 + 1];          // 证券账户
  char          szSubacctCode[8 + 1];       // 证券账户子编码
  char			szOptTrdacct[18+1];	//2015/8/3 期权合约账户
  char          szOptUndlCode[8 + 1];       // 标的证券代码
  char          szOptUndlName[16 + 1];      // 标的证券名称
  int			iStkBiz;					// 证券业务 字典[STK_BIZ]
  int			iStkBizAction;				// 证券业务行为 字典[STK_BIZ_ACTION]
  char          szOrderIdEx[64 + 1];        // 外部合同序号
};

//-------------------------------10312006:计算个股期权最大可交易数量------------------------------------
struct MATRADEAPI CReqOptMaxTradeQtyField
{
  LONGLONG      llCustCode;                 // 客户代码
  LONGLONG      llCuacctCode;               // 资产账户
  char          szStkbd[2 + 1];             // 交易板块 字典[STKBD]
  char          szTrdacct[10 + 1];          // 证券账户
  char          szOptNum[16 + 1];           // 合约编码 若为开平仓，合约编码不能为空
  char          szStkCode[8 + 1];           // 证券代码 若为证券锁定解锁，证券代码不能为空
  char          szOrderPrice[11 + 1];       // 委托价格 CPRICE4 开平仓时必送，行权与证券冻结解冻非必送
  int           iStkBiz;                    // 证券业务 字典[STK_BIZ]
  int           iStkBizAction;              // 证券业务行为 字典[STK_BIZ_ACTION]
  char          szCombNum[16+1];			// 组合编码	     2015/8/3
  char          szCombStraCode[16+1];		// 组合策略代码	 2015/8/3
  char          szLeg1Num[16+1];			// 成分一合约编码2015/8/3	
  char          szLeg2Num[16+1];			// 成分二合约编码2015/8/3
  char          szLeg3Num[16+1];			// 成分三合约编码2015/8/3	
  char          szLeg4Num[16+1];			// 成分四合约编码2015/8/3	

};

struct MATRADEAPI CRspOptMaxTradeQtyField
{
  char          chStkex;                    // 交易市场
  char          szStkbd[2 + 1];             // 交易板块 字典[STKBD]
  char          szTrdacct[10 + 1];          // 证券账户
  char          szSubAcctcode[8+1];         // 证券账户子编码2015/8/3
  char          szOptTrdacct[18+1];         // 期权合约账户  2015/8/3
  char          szOptNum[16 + 1];           // 合约编码
  char          szStkCode[8 + 1];           // 证券代码
  char          szCombNum[16+1];            // 组合编码  	 2015/8/3
  char          szCombStraCode[16+1];       // 组合策略代码	 2015/8/3
  char          szLeg1Num[16+1];			// 成分一合约编码2015/8/3
  char          szLeg2Num[16+1];			// 成分二合约编码2015/8/3
  char          szLeg3Num[16+1];			// 成分三合约编码2015/8/3
  char          szLeg4Num[16+1];			// 成分四合约编码2015/8/3
  LONGLONG      llOrderQty;                 // 委托数量 最大可委托数量
};

//-------------------------------10313019:可用资金查询------------------------------------
struct MATRADEAPI CReqOptExpendableFundField
{
  LONGLONG      llCustCode;                 // 客户代码
  LONGLONG      llCuacctCode;               // 资产账户
  char          chCurrency;                 // 货币代码 字典[CURRENCY]
  int           iValueFlag;					// 取值标志 字段用于标识，可复合取值 MARKET_VALUE、FUND_VALUE、STK_VALUE、FUND_LOAN  四个字段是否取值 0：均不计算 1：取MARKET_VALUE值 2：取FUND_VALUE值 4：取STK_VALUE值 8：取FUND_LOAN值 可复合取值
};

struct MATRADEAPI CRspOptExpendableFundField
{
  LONGLONG      llCustCode;                 // 客户代码
  LONGLONG      llCuacctCode;               // 资产账户
  char          chCurrency;                 // 货币代码 字典[CURRENCY]
  int           iIntOrg;                    // 内部机构
  char          szMarketValue[21 + 1];      // 资产总值 客户资产总额（实时）见文档
  char          szFundValue[21 + 1];        // 资金资产 资金资产总额
  char          szStkValue[21 + 1];         // 市值 非资金资产总额 = 市值
  char          szFundPrebln[21 + 1];       // 资金昨日余额
  char          szFundBln[21 + 1];          // 资金余额
  char          szFundAvl[21 + 1];          // 资金可用金额
  char          szFundFrz[21 + 1];          // 资金冻结金额
  char          szFundUfz[21 + 1];          // 资金解冻金额
  char          szFundTrdFrz[21 + 1];       // 资金交易冻结金额
  char          szFundTrdUfz[21 + 1];       // 资金交易解冻金额
  char          szFundTrdOtd[21 + 1];       // 资金交易在途金额
  char          szFundTrdBln[21 + 1];       // 资金交易轧差金额
  char          chFundStatus;               // 资金状态 字典[FUND_STATUS]
  char          szMarginUsed[21 + 1];       // 占用维持保证金
  char          szExeMargin[21 + 1];        // 行权锁定保证金
  char          szFundExeFrz[21 + 1];       // 行权冻结资金
  char			szMarginInclRlt[21+1];		//已占用保证金(含未成交) 2015/8/5
  char			szFundFeeFrz[21+1];			//资金费用冻结金额	2015/8/5
  char			szPayLater[21+1];			//垫付资金			2015/8/5
  char			szPreAdvaPay[21+1];			//预计垫资金额		2015/8/5
  char			szExpPenInt[21+1];			//预计负债利息		2015/8/5
  char			szFundDraw[21+1];			//资金可取金额		2015/8/5
  char			szFundAvlRlt[21+1];			//资金动态可用		2015/8/5
  char			szMarginInclDyn[21+1];		//动态占用保证金(含未成交)	2015/8/5
  char			szDailyInAmt[21+1];			//当日入金			2015/8/5
  char			szDailyOutAmt[21+1];		//当日出金			2015/8/5
  char          szFundRealAvl[21+1];        // 资金实际可用
};

//-------------------------------10313001:可用合约资产查询------------------------------------
struct MATRADEAPI CReqOptExpendableCuField
{
  LONGLONG      llCustCode;                 // 客户代码
  LONGLONG      llCuacctCode;               // 资产账户
  char          szStkbd[2 + 1];             // 交易板块 字典[STKBD]
  char          szTrdacct[10 + 1];          // 交易账户
  char          szOptNum[16 + 1];           // 合约编码
  char          szOptUndlCode[8 + 1];       // 标的证券代码
  char          szStkpbu[8 + 1];            // 交易单元
  char          chOptSide;                  // 持仓方向 L-权力仓，S-义务仓，C-备兑策略持仓
  char          chOptCvdFlag;               // 备兑标志 0-非备兑合约 1-备兑合约
  char          chQueryFlag;                // 查询方向 0:向后取数据 1:向前取数据 其他全部返回
  char          szQryPos[32 + 1];           // 定位串
  int           iQryNum;                    // 查询行数
};

struct MATRADEAPI CRspOptExpendableCuField
{
  char            szQryPos[32 + 1];           // 定位串
  LONGLONG        llCustCode;                 // 客户代码 
  LONGLONG        llCuacctCode;               // 资产账户 
  int             iIntOrg;                    // 内部机构 
  char            chStkex;                    // 交易市场 字典[STKEX]
  char            szStkbd[2 + 1];             // 交易板块 字典[STKBD]
  char            szStkpbu[8 + 1];            // 交易单元 
  char            szTrdacct[10 + 1];          // 证券账户 
  char            szSubacctCode[8 + 1];       // 证券账户子编码 
  char            szOptTrdacct[18 + 1];       // 期权合约账户 
  char            chCurrency;                 // 货币代码 
  char            szOptNum[16 + 1];           // 合约编码 
  char            szOptCode[32 + 1];          // 合约代码 
  char            szOptName[32 + 1];          // 合约简称 
  char            chOptType;                  // 合约类型 字典[OPT_TYPE]
  char            chOptSide;                  // 持仓方向 
  char            chOptCvdFlag;               // 备兑标志 0-非备兑合约 1-备兑合约
  LONGLONG        llOptPrebln;                // 合约昨日余额 
  LONGLONG        llOptBln;                   // 合约余额 
  LONGLONG        llOptAvl;                   // 合约可用数量 
  LONGLONG        llOptFrz;                   // 合约冻结数量 
  LONGLONG        llOptUfz;                   // 合约解冻数量 
  LONGLONG        llOptTrdFrz;                // 合约交易冻结数量 
  LONGLONG        llOptTrdUfz;                // 合约交易解冻数量 
  LONGLONG        llOptTrdOtd;                // 合约交易在途数量 
  LONGLONG        llOptTrdBln;                // 合约交易轧差数量 
  LONGLONG        llOptClrFrz;                // 合约清算冻结数量 
  LONGLONG        llOptClrUfz;                // 合约清算解冻数量 
  LONGLONG        llOptClrOtd;                // 合约清算在途数量 
  char            szOptBcost[21 + 1];         // 合约买入成本 
  char            szOptBcostRlt[21 + 1];      // 合约买入成本（实时） 
  char            szOptPlamt[21 + 1];         // 合约盈亏金额 
  char            szOptPlamtRlt[21 + 1];      // 合约盈亏金额（实时） 
  char            szOptMktVal[21 + 1];        // 合约市值 
  char            szOptPremium[21 + 1];       // 权利金 
  char            szOptMargin[21 + 1];        // 保证金 
  LONGLONG        llOptCvdAsset;              // 备兑股份数量 
  char            szOptClsProfit[21 + 1];     // 当日平仓盈亏 
  char            szSumClsProfit[21 + 1];     // 累计平仓盈亏 
  char            szOptFloatProfit[21 + 1];   // 浮动盈亏 浮动盈亏=证券市值-买入成本
  char            szTotalProfit[21 + 1];      // 总盈亏 
  LONGLONG        llOptRealPosi;              // 合约实际持仓 
  LONGLONG        llOptClsUnmatched;          // 合约平仓挂单数量 即平仓委托未成交数量
  LONGLONG        llOptDailyOpenRlt;          // 当日累计开仓数量 
  char            szOptUndlCode[8 + 1];       // 标的证券代码 
  char            szExerciseVal[21 + 1];      // 行权价值 认购权利仓的行权价值：MAX((标的-行权价), 0) * 合约单位 * 合约张数 认沽权利仓的行权价值：MAX((行权价-标的价), 0) * 合约单位 * 合约张数
};

//-------------------------------10313002:可用备兑股份查询------------------------------------
struct MATRADEAPI CReqOptExpendableCvdStkField
{
  LONGLONG      llCustCode;                 // 客户代码
  LONGLONG      llCuacctCode;               // 资产账户
  char          szStkbd[2 + 1];             // 交易板块 字典[STKBD]
  char          szTrdacct[10 + 1];          // 交易账户
  char          szOptCode[8 + 1];           // 证券代码
  char          szStkpbu[8 + 1];            // 交易单元
  char          chQueryFlag;                // 查询方向 0:向后取数据 1:向前取数据 其他全部返回
  char          szQryPos[32 + 1];           // 定位串
  int           iQryNum;                    // 查询行数
};

struct MATRADEAPI CRspOptExpendableCvdStkField
{
  char          szQryPos[32 + 1];           // 定位串
  int           iIntOrg;                    // 内部机构
  LONGLONG      llCustCode;                 // 客户代码
  LONGLONG      llCuacctCode;               // 资产账户
  char          szStkbd[2 + 1];             // 交易板块 字典[STKBD]
  char          szStkpbu[8 + 1];            // 交易单元
  char          szTrdacct[10 + 1];          // 证券账户
  char          szSubacctCode[8 + 1];       // 证券账户子编码
  char			szOptTrdacct[18+1];			// 期权合约账户				2015/8/5
  char          chCurrency;                 // 货币代码 字典[CURRENCY]
  char          szStkCode[8 + 1];           // 证券代码
  char          szStkName[16 + 1];          // 证券名称
  char          chStkCls;                   // 证券类别 字典[STK_CLS]
  LONGLONG      llCvdStkPrebln;             // 备兑股份昨日余额
  LONGLONG      llCvdStkBln;                // 备兑股份余额
  LONGLONG      llCvdStkAvl;                // 备兑股份可用
};

//-------------------------------10313003:个股期权当日委托查询------------------------------------
struct MATRADEAPI CReqOptCurrDayOrderField
{
  LONGLONG      llCustCode;                 // 客户代码 两项不能同时为空
  LONGLONG      llCuacctCode;               // 资产账户
  char          szStkbd[2 + 1];             // 交易板块 字典[STKBD]
  char          szTrdacct[10 + 1];          // 交易账户
  char          szOptNum[32 + 1];           // 合约编码
  char          szOptUndlCode[8 + 1];       // 标的证券代码
  char          szCombStraCode[16+1];		// 组合策略代码        2015/8/5
  char          szOrderId[10 + 1];          // 合同序号
  int           iOrderBsn;                  // 委托批号
  int           iStkBiz;                    // 证券业务 字典[STK_BIZ]
  int           iStkBizAction;              // 证券业务行为 字典[STK_BIZ_ACTION]
  char          chOrderStatus;              // 委托状态
  char          szOwnerType[3 + 1];         // 订单所有类型  
  char          chQueryFlag;                // 查询方向 0:向后取数据 1:向前取数据 其他全部返回
  char          szQryPos[32 + 1];           // 定位串
  int           iQryNum;                    // 查询行数
};

struct MATRADEAPI CRspOptCurrDayOrderField
{
  char          szQryPos[32 + 1];           // 定位串
  int           iTrdDate;                   // 交易日期
  int           iOrderDate;                 // 委托日期
  char          szOrderTime[25 + 1];        // 委托时间
  int           iOrderBsn;                  // 委托批号
  char          szOrderId[10 + 1];          // 合同序号
  char          chOrderStatus;              // 委托状态
  char          chOrderValidFlag;           // 委托有效标志
  int           iIntOrg;                    // 内部机构
  LONGLONG      llCustCode;                 // 客户代码
  LONGLONG      llCuacctCode;               // 资产账户
  char          chStkex;                    // 交易市场 字典[STKEX]
  char          szStkbd[2 + 1];             // 交易板块 字典[STKBD]
  char          szStkpbu[8 + 1];            // 交易单元
  char          szTrdacct[10 + 1];          // 证券账户
  char          szSubacctCode[8 + 1];       // 证券账户子编码
  char          szOptTrdacct[18+1];			// 期权合约账户				2015/8/5
  int           iStkBiz;                    // 证券业务 字典[STK_BIZ]
  int           iStkBizAction;              // 证券业务行为 字典[STK_BIZ_ACTION]
  char          szOwnerType[3 + 1];         // 订单所有类型
  char          szOptNum[16 + 1];           // 合约编码
  char          szOptCode[32 + 1];          // 合约代码
  char          szOptName[32 + 1];          // 合约简称
  char          szCombNum[16+1];			// 组合编码				    2015/8/5       
  char          szCombStraCode[16+1];		// 组合策略代码				2015/8/5
  char          szLeg1Num[16+1];			// 成分一合约编码			2015/8/5
  char          szLeg2Num[16+1];			// 成分二合约编码			2015/8/5
  char          szLeg3Num[16+1];			// 成分三合约编码			2015/8/5
  char          szLeg4Num[16+1];			// 成分四合约编码			2015/8/5
  char          chCurrency;                 // 货币代码 字典[CURRENCY]
  char          szOrderPrice[11 + 1];       // 委托价格 CPRICE4
  LONGLONG      llOrderQty;                 // 委托数量
  char          szOrderAmt[21 + 1];         // 委托金额
  char          szOrderFrzAmt[21 + 1];      // 委托冻结金额
  char          szOrderUfzAmt[21 + 1];      // 委托解冻金额
  LONGLONG      llOfferQty;                 // 申报数量
  int           iOfferStime;                // 申报时间
  LONGLONG      llWithdrawnQty;             // 已撤单数量
  LONGLONG      llMatchedQty;               // 已成交数量
  char          szMatchedAmt[21 + 1];       // 已成交金额
  char          chIsWithdraw;               // 撤单标志
  char          chIsWithdrawn;              // 已撤单标志
  char          chOptUndlCls;               // 标的证券类别
  char          szOptUndlCode[8 + 1];       // 标的证券代码
  char          szOptUndlName[16 + 1];      // 标的证券名称
  LONGLONG      llUndlFrzQty;               // 标的券委托冻结数量
  LONGLONG      llUndlUfzQty;               // 标的券委托解冻数量
  LONGLONG      llUndlWthQty;               // 标的券已撤单数量
  char          szOfferRetMsg[64 + 1];      // 申报返回信息
  char          szOrderIdEx[64 + 1];        // 外部合同序号
  int           iOrderSn;                   // 委托序号
  char          szRawOrderId[10 + 1];       // 外部合同序号
  char          szMarginPreFrz[21 + 1];     // 预占用保证金 卖开委托时填写预冻结的保证金金额，其他情况填“0”
  char          szMarginFrz[21 + 1];        // 占用保证金 卖开成交时填写实际冻结的保证金金额，其他情况填“0”
  char          szMarginPreUfz[21 + 1];     // 预解冻保证金 买平委托时填写预解冻的保证金金额，其他情况填“0”
  char          szMarginUfz[21 + 1];        // 解冻保证金 买平成交时填写实际解冻的保证金金额，其他情况填“0”
};

//-------------------------------10313004:个股期权当日成交查询------------------------------------
struct MATRADEAPI CReqOptCurrDayFillField
{
  LONGLONG      llCustCode;                 // 客户代码 两项不能同时为空
  LONGLONG      llCuacctCode;               // 资产账户
  char          szStkbd[2 + 1];             // 交易板块 字典[STKBD]
  char          szTrdacct[10 + 1];          // 交易账户
  char          szOptNum[32 + 1];           // 合约编码
  char          szOptUndlCode[8 + 1];       // 标的证券代码
  char          szCombStraCode[16+1];		// 组合策略代码    2015/8/5
  char          szOrderId[10 + 1];          // 合同序号
  int           iOrderBsn;                  // 委托批号
  int           iStkBiz;                    // 证券业务 字典[STK_BIZ]
  int           iStkBizAction;              // 证券业务行为 字典[STK_BIZ_ACTION]
  char          szOwnerType[3+1];			// 订单所有类型    2015/8/5
  char          chQueryFlag;                // 查询方向 0:向后取数据 1:向前取数据 其他全部返回
  char          szQryPos[32 + 1];           // 定位串
  int           iQryNum;                    // 查询行数
};

struct MATRADEAPI CRspOptCurrDayFillField
{
  char          szQryPos[32 + 1];           // 定位串
  int           iTrdDate;                   // 交易日期
  char          szMatchedTime[8 + 1];       // 成交时间
  int           iOrderDate;                 // 委托日期
  int           iOrderSn;                   // 委托序号
  int           iOrderBsn;                  // 委托批号
  char          szOrderId[10 + 1];          // 合同序号
  int           iIntOrg;                    // 内部机构
  LONGLONG      llCustCode;                 // 客户代码
  LONGLONG      llCuacctCode;               // 资产账户
  char          chStkex;                    // 交易市场 字典[STKEX]
  char          szStkbd[2 + 1];             // 交易板块 字典[STKBD]
  char          szStkpbu[8 + 1];            // 交易单元
  char          szTrdacct[10 + 1];          // 证券账户
  char          szSubacctCode[8 + 1];       // 证券账户子编码
  char          szOptTrdacct[18+1];			// 期权合约账户          2015/8/5
  int           iStkBiz;                    // 证券业务 字典[STK_BIZ]
  int           iStkBizAction;              // 证券业务行为 字典[STK_BIZ_ACTION]
  char          szOwnerType[3 + 1];         // 订单所有类型
  char          szOptNum[16 + 1];           // 合约编码
  char          szOptCode[32 + 1];          // 合约代码
  char          szOptName[32 + 1];          // 合约简称
  char			szCombNum[16+1];			// 组合编码              2015/8/5
  char			szCombStraCode[16+1];		// 组合策略代码          2015/8/5
  char			szLeg1Num[16+1];			// 成分一合约编码        2015/8/5
  char			szLeg2Num[16+1];			// 成分二合约编码        2015/8/5
  char			szLeg3Num[16+1];			// 成分三合约编码        2015/8/5
  char			szLeg4Num[16+1];			// 成分四合约编码        2015/8/5
  char          chCurrency;                 // 货币代码 字典[CURRENCY]
  char          chOptUndlCls;               // 标的证券类别
  char          szOptUndlCode[8 + 1];       // 标的证券代码
  char          szOptUndlName[16 + 1];      // 标的证券名称
  char          szOrderPrice[11 + 1];       // 委托价格 CPRICE4
  LONGLONG      llOrderQty;                 // 委托数量
  char          szOrderAmt[21 + 1];         // 委托金额
  char          szOrderFrzAmt[21 + 1];      // 委托冻结金额
  char          chIsWithdraw;               // 撤单标志
  char          chMatchedType;              // 成交类型
  char          szMatchedSn[16 + 1];        // 成交编号
  char          szMatchedPrice[11 + 1];     // 成交价格 CPRICE4
  LONGLONG      llMatchedQty;               // 已成交数量
  char          szMatchedAmt[21 + 1];       // 已成交金额
  char          szOrderIdEx[10 + 1];        // 外部合同序号
  char          szMarginPreFrz[21 + 1];     // 预占用保证金 卖开委托时填写预冻结的保证金金额，其他情况填“0”
  char          szMarginFrz[21 + 1];        // 占用保证金 卖开成交时填写实际冻结的保证金金额，其他情况填“0”
  char          szMarginPreUfz[21 + 1];     // 预解冻保证金 买平委托时填写预解冻的保证金金额，其他情况填“0”
  char          szMarginUfz[21 + 1];        // 解冻保证金 买平成交时填写实际解冻的保证金金额，其他情况填“0”
  char          szMatchedFee[21+1];			// 成交费用        2015/8/5    
};

//-------------------------------10313005:个股期权合约账户查询------------------------------------
struct MATRADEAPI CReqOptAcctField
{
  LONGLONG      llCustCode;                 // 客户代码 两项不能同时为空
  LONGLONG      llCuacctCode;               // 资产账户
  char          szStkbd[2 + 1];             // 交易板块 字典[STKBD]
  char          szTrdacct[10 + 1];          // 证券账户
  char          chQueryFlag;                // 查询方向 0:向后取数据 1:向前取数据 其他全部返回
  char          szQryPos[32 + 1];           // 定位串
  int           iQryNum;                    // 查询行数
};

struct MATRADEAPI CRspOptAcctField
{
  char          szQryPos[32 + 1];           // 定位串
  LONGLONG      llCustCode;                 // 客户代码
  LONGLONG      llCuacctCode;               // 资产账户
  char          chStkex;                    // 交易市场 字典[STKEX]
  char          szStkbd[2 + 1];             // 交易板块 字典[STKBD]
  char          szTrdacct[10 + 1];          // 证券账户
  char          szSubacctCode[8 + 1];       // 证券账户子编码
  char			szOptTrdacct[18+1];			// 期权合约账户          2015/8/5
  char          chOptTrdacctLvl;            // 个股期权账户级别
  int           iIntOrg;                    // 内部机构
  int           iTrdacctSn;                 // 账户序号
  char          szTrdacctExid[10 + 1];      // 报盘账户
  char          chTrdacctStatus;            // 账户状态
  char          chTregStatus;               // 指定状态
  char          szStkpbu[8 + 1];            // 交易单元
  char          szIdType[2 + 1];            // 证件类型
  char          szIdCode[48 + 1];           // 证件号码
  char          szCustName[32 + 1];         // 客户名称
  int           iOptMarginSn;               // 保证金比例模板编号  2015/8/5 删除
  char          szQuotaVal[21 + 1];         // 买入额度
  char          szQuotaValUsed[21+1];       // 占用买入额度			 2015/8/5
  char          chOpFlag;                   // 操作标志    			 2015/8/5
  LONGLONG      llDailyEnqryCount;          // 当日询价次数
};

//-------------------------------10313006:个股期权可撤委托查询------------------------------------
struct MATRADEAPI CReqOptCanWithdrawOrderField
{
  LONGLONG      llCustCode;                 // 客户代码 两项不能同时为空
  LONGLONG      llCuacctCode;               // 资产账户
  char          szStkbd[2 + 1];             // 交易板块 字典[STKBD]
  char          szTrdacct[10 + 1];          // 交易账户
  char          szOptNum[32 + 1];           // 合约编码
  char          szOptUndlCode[8 + 1];       // 标的证券代码
  char          szOrderId[10 + 1];          // 合同序号
  int           iStkBiz;                    // 证券业务 字典[STK_BIZ]
  int           iStkBizAction;              // 证券业务行为 字典[STK_BIZ_ACTION]
  char          chQueryFlag;                // 查询方向 0:向后取数据 1:向前取数据 其他全部返回
  char          szQryPos[32 + 1];           // 定位串
  int           iQryNum;                    // 查询行数
};

struct MATRADEAPI CRspOptCanWithdrawOrderField
{
  char          szQryPos[32 + 1];           // 定位串
  int           iTrdDate;                   // 交易日期
  int           iOrderDate;                 // 委托日期
  char          szOrderTime[25 + 1];        // 委托时间
  int           iOrderBsn;                  // 委托批号
  char          szOrderId[10 + 1];          // 合同序号
  char          chOrderStatus;              // 委托状态
  char          chOrderValidFlag;           // 委托有效标志
  int           iIntOrg;                    // 内部机构
  LONGLONG      llCustCode;                 // 客户代码
  LONGLONG      llCuacctCode;               // 资产账户
  char          chStkex;                    // 交易市场 字典[STKEX]
  char          szStkbd[2 + 1];             // 交易板块 字典[STKBD]
  char          szStkpbu[8 + 1];            // 交易单元
  char          szTrdacct[10 + 1];          // 证券账户
  char          szSubacctCode[8 + 1];       // 证券账户子编码
  char			szOptTrdacct[18+1];			// 期权合约账户           2015/8/5
  int           iStkBiz;                    // 证券业务 字典[STK_BIZ]
  int           iStkBizAction;              // 证券业务行为 字典[STK_BIZ_ACTION]
  char          szOwnerType[3 + 1];         // 订单所有类型
  char          szOptNum[16 + 1];           // 合约编码
  char          szOptCode[32 + 1];          // 合约代码
  char          szOptName[32 + 1];          // 合约简称
  char          chCurrency;                 // 货币代码 字典[CURRENCY]
  char          szOrderPrice[11 + 1];       // 委托价格 CPRICE4
  LONGLONG      llOrderQty;                 // 委托数量
  char          szOrderAmt[21 + 1];         // 委托金额
  char          szOrderFrzAmt[21 + 1];      // 委托冻结金额
  char          szOrderUfzAmt[21 + 1];      // 委托解冻金额
  LONGLONG      llOfferQty;                 // 申报数量
  int           iOfferStime;                // 申报时间
  LONGLONG      llWithdrawnQty;             // 已撤单数量
  LONGLONG      llMatchedQty;               // 已成交数量
  char          szMatchedAmt[21 + 1];       // 已成交金额
  char          chIsWithdraw;               // 撤单标志
  char          chIsWithdrawn;              // 已撤单标志
  char          chOptUndlCls;               // 标的证券类别
  char          szOptUndlCode[8 + 1];       // 标的证券代码
  char          szOptUndlName[16 + 1];      // 标的证券名称
  LONGLONG      llUndlFrzQty;               // 标的券委托冻结数量
  LONGLONG      llUndlUfzQty;               // 标的券委托解冻数量
  LONGLONG      llUndlWthQty;               // 标的券已撤单数量
  char          szMarginPreFrz[21 + 1];     // 预占用保证金 卖开委托时填写预冻结的保证金金额，其他情况填“0”
  char          szMarginFrz[21 + 1];        // 占用保证金 卖开成交时填写实际冻结的保证金金额，其他情况填“0”
  char          szMarginPreUfz[21 + 1];     // 预解冻保证金 买平委托时填写预解冻的保证金金额，其他情况填“0”
  char          szMarginUfz[21 + 1];        // 解冻保证金 买平成交时填写实际解冻的保证金金额，其他情况填“0”
};

//-------------------------------10102509:客户适当性匹配产品信息查询------------------------------------
struct MATRADEAPI CReqOptQryCustAppropriateMatchInfoField
{
  LONGLONG      llCustCode;                 // 客户代码
  LONGLONG      llCuacctCode;               // 资产账户
};

struct MATRADEAPI CRspOptQryCustAppropriateMatchInfoField
{
  LONGLONG      llCustCode;                 // 客户代码
  char          szStkbd[2 + 1];             // 交易板块
  char          szTrdacct[10 + 1];          // 证券账户
  char          szStkBizes[512 + 1];        // 证券业务(复数)
  char          szStkBizActions[512 + 1];   // 证券业务行为(复数)
};

//-------------------------------10102510:客户适当性信息查询------------------------------------
struct MATRADEAPI CReqOptQryCustAppropriateInfoField
{
  LONGLONG      llCustCode;                 // 客户代码
  LONGLONG      llCuacctCode;               // 资产账户
};

struct MATRADEAPI CRspOptQryCustAppropriateInfoField
{
  LONGLONG      llCustCode;                 // 客户代码
  char          chInvestorType;             // 投资者类型
  int           iProfInvestorExpDate;       // 专业投资者失效日期
  char          chLowestRiskFlag;           // 最低风险等级客户标志
  char          chRatingLvl;                // 测评等级
  int           iRatingDate;                // 测评日期
  int           iRatingExpDate;             // 测评失效日期
  char          szInvestPro[32 + 1];        // 投资品种
  char          chInvestLmt;                // 投资期限
  char          chExpectIncome;             // 预期收益
  char          chIsSign;                   // 是否签署风险警示书
};

//-------------------------------10102511:客户风险警示书签署------------------------------------
struct MATRADEAPI CReqOptCustRiskSignField
{
  LONGLONG      llCustCode;                 // 客户代码
  LONGLONG      llCuacctCode;               // 资产账户
  char          chIsSign;                   // 是否签署风险警示书
  char          szRemark[128 + 1];          // 备注
};

struct MATRADEAPI CRspOptCustRiskSignField
{
};

//-------------------------------00102020:成交回报推送------------------------------------
// 成交信息
struct MATRADEAPI CRtnOptOrderFillField
{
  int           iMatchedDate;               // 成交日期
  char          szMatchedTime[8 + 1];       // 成交时间
  char          chStkex;                    // 交易市场 字典[STKEX]
  char          szStkbd[2 + 1];             // 交易板块 字典[STKBD]
  char          szMatchedSn[16 + 1];        // 成交编号
  char          szStkCode[8 + 1];           // 证券代码
  char          szOrderId[10 + 1];          // 合同序号
  char          szTrdacct[16 + 1];          // 交易账户
  LONGLONG      llMatchedQty;               // 本次成交数量 撤单成交时数为负数
  char          szMatchedPrice[11 + 1];     // 本次成交价格
  char          szMatchedAmt[21 + 1];       // 成交金额
  char          szRltSettAmt[21 + 1];       // 实时清算金额
  char          szFundAvl[21 + 1];          // 资金可用金额（成交后）
  LONGLONG      llStkAvl;                   // 证券可用数量（成交后）
  char          chIsWithdraw;               // 撤单标志 字典[IS_WITHDRAW]
  int           iOrderBsn;                  // 委托批号
  int           iCuacctSn;                  // 账户序号
  char          chMatchedType;              // 成交类型 ‘0’:内部撤单成交 ‘1’:非法委托撤单成交 ‘2’:交易所成交（含主动撤单成交与撮合委托成交）
  int           iStkBiz;                    // 证券业务
  int           iStkBizAction;              // 业务行为
  char          szOfferRetMsg[64 + 1];      // 申报信息 交易所废单时返回废单原因
  char          szTotalMatchedAmt[21 + 1];  // 累计成交金额
};

// 委托信息
struct MATRADEAPI CRtnOptOrderField
{
  char          chStkex;                    // 交易市场 字典[STKEX]
  char          szStkbd[2 + 1];             // 交易板块 字典[STKBD]
  int           iOrderDate;                 // 委托日期
  char          szStkCode[8 + 1];           // 证券代码
  int           iOrderBsn;                  // 委托批号
  char          szOrderId[10 + 1];          // 合同序号
  LONGLONG      llCustCode;                 // 客户代码
  LONGLONG      llCuacctCode;               // 资产账户
  int           iCuacctSn;                  // 账户序号
  char          szTrdacct[16 + 1];          // 交易账户
  char          szOrderPrice[11 + 1];       // 委托价格
  LONGLONG      llOrderQty;                 // 委托数量
  char          szOrderAmt[21 + 1];         // 委托金额
  char          szOrderFrzAmt[21 + 1];      // 委托冻结金额
  char          chOrderStatus;              // 委托状态 字典[ORDER_STATUS] 本次成交后委托的状态
  int           iStkBiz;                    // 证券业务
  int           iStkBizAction;              // 证券业务行为
  LONGLONG      llWithdrawnQty;             // 已撤单数量
  LONGLONG      llTotalMatchedQty;          // 累计成交数量
  char          szStkpbu[8 + 1];            // 交易单元
};

// 合约信息
struct MATRADEAPI CRtnOptContractField
{
  char          chStkex;                    // 交易市场 字典[STKEX]
  char          szStkbd[2 + 1];             // 交易板块 字典[STKBD]
  char          szStkCode[8 + 1];           // 证券代码
  char          szTrdacct[16 + 1];          // 交易账户
  LONGLONG      llCustCode;                 // 客户代码
  LONGLONG      llCuacctCode;               // 资产账户
  int           iStkBiz;                    // 证券业务
  int           iStkBizAction;              // 证券业务行为
  char          szSubacctCode[8 + 1];       // 证券账户子编码
  char          szOptTrdacct[18 + 1];       // 期权合约账户
  char          szOwnerType[3 + 1];         // 订单所有类型
  char          szOptCode[32 + 1];          // 合约代码
  char          szOptName[32 + 1];          // 合约简称
  char          chCurrency;                 // 货币代码
  char          chOptUndlCls;               // 标的证券类别
  char          szOptUndlCode[8 + 1];       // 标的证券代码
  char          szOptUndlName[16 + 1];      // 标的证券名称
  char          szMarginPreFrz[21 + 1];     // 预占用保证金  卖开委托时填写预冻结的保证金金额，其他情况填“0”
  char          szMarginFrz[21 + 1];        // 占用保证金    卖开成交时填写实际冻结的保证金金额，其他情况填“0”
  char          szMarginPreUfz[21 + 1];     // 预释放保证金  买平委托时填写预解冻的保证金金额，其他情况填“0”
  char          szMarginUfz[21 + 1];        // 释放保证金    买平成交时填写实际解冻的保证金金额，其他情况填“0”
};

//-------------------------------00102020:确认回报推送------------------------------------
struct MATRADEAPI CRtnOptOrderConfirmField
{
  char          chStkex;                    // 交易市场
  char          szStkCode[8 + 1];           // 证券代码
  char          szOrderId[10 + 1];          // 合同序号
  char          szTrdacct[16 + 1];          // 交易账户
  char          chIsWithdraw;               // 撤单标志
  LONGLONG      llCustCode;                 // 客户代码
  LONGLONG      llCuacctCode;               // 资产账户
  int           iOrderBsn;                  // 委托批号
  int           iCuacctSn;                  // 账户序号
  char          szStkbd[2 + 1];             // 交易板块
  char          chOrderStatus;              // 委托状态
  int           iStkBiz;                    // 证券业务
  int           iStkBizAction;              // 业务行为
  int           iOrderDate;                 // 委托日期
  int           iOrderSn;                   // 委托序号
  int           iIntOrg;                    // 内部机构
  char          szStkpbu[8 + 1];            // 交易单元
  char          szOrderPrice[21 + 1];       // 委托价格
  LONGLONG      llOrderQty;                 // 委托数量
  char          szSubacctCode[8 + 1];       // 证券账户子编码
  char          szOptTrdacct[18 + 1];       // 期权合约账户
  char          szOptCode[32 + 1];          // 合约代码
  char          szOptName[32 + 1];          // 合约简称
  char          chCurrency;                 // 货币代码
  char          chOptUndlCls;               // 标的证券类别
  char          szOptUndlCode[8 + 1];       // 标的证券代码
  char          szOptUndlName[16 + 1];      // 标的证券名称
};

//组合策略文件查询    2015/8/5
struct MATRADEAPI CReqOptCombStraField
{
	char szStkbd[2+1];        //交易板块		   625
	char szCombStraCode[16+1];//组合策略代码	   8928
	char chQueryFlag;		  //查询方向		   8987
	char szQueryPos[32+1];    //定位串			   8991
	int  iQueryNum;		      //查询行数		   8992
		
};
struct MATRADEAPI CRspOptCombStraField
{
	char szQueryPos[32+1];			//定位串						   8991
	char chStkex;					// 交易市场						   207
	char szStkbd[2+1];				// 交易板块						   625
	char szCombStraCode[16+1];		// 组合策略代码					   8928
	char szCombStraName[32+1];		// 组合策略名称					 8936
	char chSameExpDate;				// 到期日是否相同				   9095
	char chSameUndl;				//标的是否相同					   9096
	char chAutoSplitDay;			// 自动解除组合日				   326
	int  iLegCnt;					// 成分合约个数					   9090
	char  chLeg1Type;				// 成分一合约类型				   8930
	char  chLeg1Side;				//成分一持仓方向				   8931
	int iLeg1ExePrcSeq;			    //成分一行权价高低顺序			   8932
	int iLeg1ExpDateSeq;			// 成分一合约到期日顺序			   8933
	int iLeg1PosiUnit;			    // 成分一单份持仓数量			   8934
	char chLeg2Type;				// 成分二合约类型				   8935
	char chLeg2Side;				//成分二持仓方向				   9080
	int iLeg2ExePrcSeq;			   //成分二行权价高低顺序			   9081
	int iLeg2ExpDateSeq;			// 成分二合约到期日顺序			   8929
	int iLeg2PosiUnit;			   // 成分二单份持仓数量			   9083
	char chLeg3Type;				// 成分三合约类型				   9084
	char chLeg3Side;				//成分三持仓方向					9085
	int iLeg3ExePrcSeq;			   //成分三行权价高低顺序			   9086
	int iLeg3ExpDateSeq;			// 成分三合约到期日顺序			   9087
	int iLeg3PosiUnit;			    // 成分三单份持仓数量			   9088
	char  chLeg4Type;				// 成分四合约类型				   9089
	char  chLeg4Side;				// 成分四持仓方向				   9091
	int iLeg4ExePrcSeq;			    // 成分四行权价高低顺序			   9092
	int iLeg4ExpDateSeq;			// 成分四合约到期日顺序			   9093
	int iLeg4PosiUnit;			    // 成分四单份持仓数量			   9094
		

};
// 组合保证金委托  2015/8/5
struct MATRADEAPI CReqOptCombStraOrderField
{
	LONGLONG	llCustCode	;		//客户代码				  8902
	LONGLONG	llCuacctCode	;	//资产账户				  8920
	int		iIntOrg;				//内部机构				  8911
	char	szStkbd[2+1];			//交易板块				  625
	char	szTrdacct[10+1];		//证券账户				  448
	char	szCombNum[16+1];		//组合编码				  8900
	char	szCombStraCode[16+1];	//组合策略代码			  8928
	LONGLONG	llOrderQty;			//委托数量				  38
	char	szLeg1Num[16+1]	;		//成分一合约编码		  9090
	char	szLeg2Num[16+1]	;		//成分二合约编码		  9091
	char	szLeg3Num[16+1]	;		//成分三合约编码		  9092
	char	szLeg4Num[16+1];		//成分四合约编码		  9094
	int		iStkBiz	;				//证券业务				  8842
	int		iStkBizAction;			//证券业务行为			  40
	char	szStkpbu[8+1];			//交易单元				  8843
	int		iOrderBsn	;			//委托批号				  66
	char	szClientInfo[256+1];	//终端信息				  9039
	char	chSecurityLevel;		//安全手段				  9080
	char	szSecurityInfo[256+1];	//安全信息				  9081
	char	szOrderIdEx[64+1];		//外部合同序号			  9093
	char	chEncryptType;			//加密方式				  9085
	char    szEncryptKey[32+1];		//加密因子				  9086
	
};
struct MATRADEAPI CRspOptCombStraOrderField
{
	int     iOrderBsn;					  //委托批号		   66
	char	szOrderId[10+1];			  //合同序号		   11
	LONGLONG	llCuacctCode;			  //资产账户		   8920
	LONGLONG	llOrderQty;				  //委托数量		   38
	char	szStkpbu[8+1];				  //交易单元		   8843
	char	szStkbd[2+1];				  //交易板块		   625
	char	szTrdacct[10+1];			  //证券账户		   448
	char	szSubAcctcode[8+1];			  //证券账户子编码		9099
	char	szOptTrdacct[18+1];			  //期权合约账户		 9098
	char	szCombNum[16+1];			  //组合编码		   8900
	char	szCombStraCode[16+1];		  //组合策略代码		 8928
	char	szLeg1Num[16+1];			  //成分一合约编码		9090
	char	szLeg2Num[16+1];			  //成分二合约编码		9091
	char	szLeg3Num[16+1];			  //成分三合约编码		9092
	char	szLeg4Num[16+1];			  //成分四合约编码		9094
	int		iStkBiz;					  //证券业务		   8842
	int		iStkBizAction;				  //证券业务行为		 40
	char	szOrderIdEx[64+1];			  //外部合同序号		 9093
			

};

//可用组合持仓  2015/8/5
struct MATRADEAPI CReqOptCombStraPosField
{
	LONGLONG    llCustCode;					  //客户代码	CUST_CODE	BIGINT	X	8902
	LONGLONG	llCuacctCode;				  //资产账户	CUACCT_CODE	BIGINT	X	8920
	char		szStkbd[2+1];				  //交易板块	STKBD	CHAR(2)	X	625
	char		szTrdacct[10+1];			  //交易账户	TRDACCT	VARCHAR(10)	X	448
	char		szCombStraCode[16+1];		  //组合策略代码	COMB_STRA_CODE	VARCHAR(16)	X	8928
	char		szLeg1Num[16+1];			  //成分一合约编码	LEG1_NUM	VARCHAR(16)	X	9090
	char		szLeg2Num[16+1];			  //成分二合约编码	LEG2_NUM	VARCHAR(16)	X	9091
	char		szLeg3Num[16+1];			  //成分三合约编码	LEG3_NUM	VARCHAR(16)	X	9092
	char		szLeg4Num[16+1];			  //成分四合约编码	LEG4_NUM	VARCHAR(16)	X	9094
	char		chQueryFlag;				  //查询方向	QUERY_FLAG	CHAR(1)	X	9080
	char		szQueryPos[32+1];			  //定位串	QRY_POS	VARCHAR(32)	X	8991
	int			iQueryNum;					  //查询行数	QRY_NUM	INTEGER	X	8992
	
	
};
struct MATRADEAPI CRspOptCombStraPosField
{
	char		szQueryPos[32+1];		  //定位串					 8991
	LONGLONG	llCustCode;				  //客户代码				8902
	LONGLONG	llCuacctCode;			  //资产账户				8920
	int			iIntOrg;				  //内部机构				8911
	char		chStkex;				  //交易市场				207
	char		szStkbd[2+1];			  //交易板块				625
	char		szStkpbu[8+1];			  //交易单元				8843
	char		szTrdacct[10+1];		  //证券账户				448
	char		szSubacctCode[8+1];		  //证券账户子编码			 9099
	char		szOptTrdacct[18+1];		  //期权合约账户			  9098
	char		chCurrency;				  //货币代码				15
	char		szCombStraCode[16+1];	  //组合策略代码			  8928
	char		szCombStraName[32+1];	  //组合策略名称			  8936
	LONGLONG	llCombPrebln;			  //组合持仓昨日余额		8860
	LONGLONG	llCombBln;				  //组合持仓余额			  8861
	LONGLONG	llCombAvl;				  //组合持仓可用			  8869
	LONGLONG	llCombTrdFrz;			  //组合持仓交易冻结		8872
	LONGLONG	llCombTrdUfz;			  //组合持仓交易解冻		8873
	LONGLONG	llCombTrdOtd;			  //组合持仓交易在途		8874
	LONGLONG	llCombTrdBln;			  //组合持仓交易轧差		8867
	LONGLONG	llCombClrFrz;			  //组合持仓清算冻结		8887
	LONGLONG	llCombClrUfz;			  //组合持仓清算解冻		8888
	LONGLONG	llCombClrOtd;			  //组合持仓清算在途		8889
	LONGLONG	llSecuCombMargin;		  //组合占用保证金			 8871
	int			iLegCnt;				  //成分合约个数			  8875
	char		szLeg1Num[16+1];		  //成分一合约编码			 9090
	char		chLeg1Type;				  //成分一合约类型			 8877
	char		chLeg1Side;				  //成分一持仓方向			 8878
	LONGLONG	llLeg1Posi;				  //成分一持仓数量			 8879
	char		szLeg2Num[16+1];		  //成分二合约编码			 9091
	char		chLeg2Type;				  //成分二合约类型			 9084
	char		chLeg2Side;				  //成分二持仓方向			 9086
	LONGLONG	llLeg2Posi;				  //成分二持仓数量			 9087
	char		szLeg3Num[16+1];		  //成分三合约编码			 9092
	char		chLeg3Type;				  //成分三合约类型			 9093
	char		chLeg3Side;				  //成分三持仓方向			 9089
	LONGLONG	llLeg3Posi;				  //成分三持仓数量			 9095
	char		szLeg4Num[16+1];		  //成分四合约编码			 9094
	char		chLeg4Type;				  //成分四合约类型			 9096
	char		chLeg4Side;				  //成分四持仓方向			 9097
	LONGLONG	llLeg4Posi;				  //成分四持仓数量			 8876
		
		
};

//可用组合持仓明细
struct MATRADEAPI CReqOptCombStraPosDetailField
{
	LONGLONG    llCustCode;				   	//客户代码	CUST_CODE	BIGINT	X	8902
	LONGLONG	llCuacctCode;			   	//资产账户	CUACCT_CODE	BIGINT	X	8920
	char		szStkbd[2+1];			   	//交易板块	STKBD	CHAR(2)	X	625
	char		szTrdacct[10+1];		   	//交易账户	TRDACCT	VARCHAR(10)	X	448
	char		szCombNum[16+1];		   	//组合编码	COMB_NUM	VARCHAR(16)	X	8900
	char		szCombStraCode[16+1];	   	//组合策略代码	COMB_STRA_CODE	VARCHAR(16)	X	8928
	char		szLeg1Num[16+1];		   	//成分一合约编码	LEG1_NUM	VARCHAR(16)	X	9090
	char		szLeg2Num[16+1];		   	//成分二合约编码	LEG2_NUM	VARCHAR(16)	X	9091
	char		szLeg3Num[16+1];		   	//成分三合约编码	LEG3_NUM	VARCHAR(16)	X	9092
	char		szLeg4Num[16+1];		   	//成分四合约编码	LEG4_NUM	VARCHAR(16)	X	9094
	char		chQueryFlag;			   	//查询方向	QUERY_FLAG	CHAR(1)	X	9080
	char		szQueryPos[32+1];		   	//定位串	QRY_POS	VARCHAR(32)	X	8991
	int			iQueryNum;				   	//查询行数	QRY_NUM	INTEGER	X	8992
	
};
struct MATRADEAPI CRspOptCombStraPosDetailField
{
	char		szQueryPos[32+1];		 //定位串						   8991
	LONGLONG	llCustCode;				 //客户代码						  8902
	LONGLONG	llCuacctCode;			 //资产账户						  8920
	int			iIntOrg;				 //内部机构						  8911
	char		chStkex;				 //交易市场						  207
	char		szStkbd[2+1];			 //交易板块						  625
	char		szStkpbu[8+1];			 //交易单元						  8843
	char		szTrdacct[10+1];		 //证券账户						  448
	char		szSubacctCode[8+1];		 //证券账户子编码				   9099
	char		szOptTrdacct[18+1];		 //期权合约账户					9098
	char		chCurrency;				 //货币代码						  15
	char		szCombNum[16+1];		 //组合编码						  8900
	char		szCombStraCode[16+1];	 //组合策略代码					8928
	char		szCombStraName[32+1];	 //组合策略名称					8936
	LONGLONG	llCombPrebln;			 //组合持仓昨日余额				  8860
	LONGLONG	llCombBln;				 //组合持仓余额					8861
	LONGLONG	llCombAvl;				 //组合持仓可用					8869
	LONGLONG	llCombTrdFrz;			 //组合持仓交易冻结				  8872
	LONGLONG	llCombTrdUfz;			 //组合持仓交易解冻				  8873
	LONGLONG	llCombTrdOtd;			 //组合持仓交易在途				  8874
	LONGLONG	llCombTrdBln;			 //组合持仓交易轧差				  8867
	LONGLONG	llCombClrFrz;			 //组合持仓清算冻结				  8887
	LONGLONG	llCombClrUfz;			 //组合持仓清算解冻				  8888
	LONGLONG	llCombClrOtd;			 //组合持仓清算在途				  8889
	LONGLONG	llSecuCombMargin;		 //组合占用保证金				   8871
	int			iLegCnt;				 //成分合约个数					8875
	char		szLeg1Num[16+1];		 //成分一合约编码				   9090
	char		chLeg1Type;				 //成分一合约类型				   8877
	char		chLeg1Side;				 //成分一持仓方向				   8878
	LONGLONG	llLeg1Posi;				 //成分一持仓数量				   8879
	char		szLeg2Num[16+1];		 //成分二合约编码				   9091
	char		chLeg2Type;				 //成分二合约类型				   9084
	char		chLeg2Side;				 //成分二持仓方向				   9086
	LONGLONG	llLeg2Posi;				 //成分二持仓数量				   9087
	char		szLeg3Num[16+1];		 //成分三合约编码				   9092
	char		chLeg3Type;				 //成分三合约类型				   9093
	char		chLeg3Side;				 //成分三持仓方向				   9089
	LONGLONG	llLeg3Posi;				 //成分三持仓数量				   9095
	char		szLeg4Num[16+1];		 //成分四合约编码				   9094
	char		chLeg4Type;				 //成分四合约类型				   9096
	char		chLeg4Side;				 //成分四持仓方向				   9097
	LONGLONG	llLeg4Posi;				 //成分四持仓数量				   8876
	
};

//客户结算单查询
struct MATRADEAPI CReqOptSettListField
{
	int		 iTrdDate;		//	交易日期	TRD_DATE	INTEGER	√
	LONGLONG llCuacctCode;  //	资产帐号	CUACCT_CODE	BIGINT	√
	LONGLONG llCustCode;	//	客户代码	CUST_CODE	BIGINT	√
	char     chCurrency;    //	货币代码	CURRENCY	CHAR(1)	√

};
struct MATRADEAPI CRspOptSettListField
{
	int      iTrdDate;				//交易日期	TRD_DATE	INTEGER
	int      iIntOrg;				//内部机构	INT_ORG	SMALLINT
	LONGLONG llCustCode;		    //客户代码	CUST_CODE	BIGINT
	char     szCustName[64+1];      //客户名称	CUST_NAME	VARCHAR(64)
	LONGLONG llCuacctCode;		    //资产账户	CUACCT_CODE	BIGINT
	char     chCurrency;			//货币代码	CURRENCY	CHAR(1)
	char     szFundPrebln[21+1];	//期初结存	FUND_PREBLN	CMONEY
	char     szFundBln[21+1];		//期末结存	FUND_BLN	CMONEY
	char     szFundAvl[21+1];		//可用资金	FUND_AVL	CMONEY
	char     szFundExeFrz[21+1];	//行权资金冻结金额	FUND_EXE_FRZ	CMONEY
	char     szFundExeMargin[21+1];	//行权冻结维持保证金	FUND_EXE_MARGIN	CMONEY
	char     szFundUsedMargin[21+1];//占用保证金	FUND_USED_MARGIN	CMONEY
	char     szPaylater[21+1];		//垫付资金	PAYLATER	CMONEY
	char     szExpectPnint[21+1];	//预计垫资罚息	EXPECT_PNINT	CMONEY
	char     szRepayPaylater[21+1];	//归还垫资	REPAY_PAYLATER	CMONEY
	char     szRepayPnint[21+1];	//归还罚息	REPAY_PNINT	CMONEY
	char     szRemitPnint[21+1];	//减免罚息	REMIT_PNINT	CMONEY
	char     szInterstIncome[21+1];	//利息归本	INTERST_INCOME	CMONEY
	char     szInterstIncomeTax[21+1];//利息税	INTERST_INCOME_TAX	CMONEY
	char     szInAmt[21+1];			//银衍入金	IN_AMT	CMONEY
	char     szOutAmt[21+1];		//银衍出金	OUT_AMT	CMONEY
	char     szPremiumPay[21+1];	//权利金收付	PREMIUM_PAY	CMONEY
	char     szExecPay[21+1];		//行权收付	EXEC_PAY	CMONEY
	char     szSXFFee[21+1];		//手续费	SXF_FEE	CMONEY
	char     szQsfFee[21+1];		//结算费	QSF_FEE	CMONEY
	char     szJsfFee[21+1];		//经手费	JSF_FEE	CMONEY
	char     szJysJsfFee[21+1];		//交易所经手费	JYS_JSF_FEE	CMONEY
	char     szXqghFee[21+1];		//行权过户费	XQGH_FEE	CMONEY
	char     szXqjsfFee[21+1];		//行权结算费	XQJSF_FEE	CMONEY
	char     szXqsxfFee[21+1];		//行权手续费	XQSXF_FEE	CMONEY
	LONGLONG llOptFloatProfit;	    //浮动盈亏	OPT_FLOAT_PROFIT	BIGINT
	LONGLONG llQuotaValUsed;	    //占用买入额度	QUOTA_VAL_USED	BIGINT
	LONGLONG llQuotaVal;		    //买入额度	QUOTA_VAL	BIGINT
	char     szRightMktVal[21+1];	//权利仓市值	RIGHT_MKT_VAL	CMONEY
	char     szDuteMktVal[21+1];	//义务仓市值	DUTE_MKT_VAL	CMONEY
	char     szMarginRiskRate[8+1];	//保证金风险率	MARGIN_RISK_RATE	CRATE
	char     szAddMarginAmt[21+1];	//应追加保证金	ADD_MARGIN_AMT	CMONEY
	char     szAddMarginNotice[2048+1];		//追保通知内容	ADD_MARGIN_NOTICE	VARCHAR(2048)
	char     chConfirmFlag;			//客户确认标志	CONFIRM_FLAG	CHAR(1)
	char     szConfirmTime[25+1];	//客户确认时间	CONFIRM_TIME	DATETIME
};

//客户结算单确认
struct MATRADEAPI CReqOptSettListConfirmField
{
	int           iTrdDate;                     // 交易日期
	LONGLONG     llCuacctCode;                 // 资产帐号
	LONGLONG     llCustCode;                   // 客户代码
	char          chCurrency;					// 货币代码
};
struct MATRADEAPI CRspOptSettListConfirmField
{
	//none
};

//银衍转账 Bank Derivative Transfer
struct MATRADEAPI CReqOptBankDeriTransField
{
	LONGLONG llCuacctCode;			   //资产账户
	char     chCurrency;			   //货币代码
	char     szFundPwd[32+1];		   //资金密码
	char     szBankCode[4+1];		   //银行代码
	char     szBankPwd[32+1];		   //银行密码
	char     chTransType;			   //转账类型
	char     szTransAmt[21+1];		   //转账金额
	char     chEncryptType;			   //加密方式
	char     szEncryptKey[32+1];	   //加密因子
	char     szOpRemark[128+1];		   //操作备注
	
};
struct MATRADEAPI CRspOptBankDeriTransField
{
	LONGLONG llSerialNo;				//流水序号
};

//银衍交易配置信息Bank Derivative Info
struct MATRADEAPI CReqOptBankDeriInfoField
{
	char          chCurrency;					// 货币代码
	int			  iExtOrg;                     // 外部机构
	int           iIntOrg;                     // 内部机构
	char          szCubsbTrdId[2 + 1];          // 银衍业务标识
};
struct MATRADEAPI CRspOptBankDeriInfoField
{
	int			  iExtOrg;                      // 外部机构
	int			  iIntOrg;                      // 内部机构
	char          chCurrency;					// 货币代码
	char          szCubsbTrdId[2 + 1];          // 银衍业务标识
	char          chChkId;						// 校验身份
	char          chChkFundPwd;					// 校验资金密码
	char          chChkBankPwd;					// 校验银行密码
	char          chChkBankAcct;				// 校验银行账户
	char          chSendToBank;					// 发送银行标志
	char          chSendCuacct;					// 发送资产账户
	char          szChannels[32 + 1];           // 操作渠道
	char          szUserTypes[16 + 1];          // 客户类型
	char          szCuacctAttrs[8 + 1];         // 资产账户属性
	char          szWeekDays[64 + 1];           // 周有效日
	int           iBgnStime;                    // 开始时间
	int           iEndStime;                    // 结束时间
};

//客户签约银行代码
struct MATRADEAPI CReqOptUserBankField
{
	char          chCurrency;					// 货币代码
	LONGLONG     llCuacctCode;                 // 资产帐户
};
struct MATRADEAPI CRspOptUserBankField
{
	char          chCurrency;					// 货币代码
	int           iExtOrg;                      // 外部机构
	char          szExtOrgName[32 + 1];         // 外部机构名称
};

//对账单行权交割流水Statement Delivery History
struct MATRADEAPI CReqOptStateDeliHisField
{
	LONGLONG     llCustCode;                   // 客户代码
	LONGLONG     llCuacctCode;                 // 资产账户
	char          szStkbd[2 + 1];               // 交易板块
	char          szIntOrges[2048 + 1];         // 机构代码
	char          szStkBizs[2048 + 1];          // 证券业务
	int           iBgnDate;                     // 起始日期
	int           iEndDate;                     // 终止日期
	int           iQryPos;                      // 定位串
	int           iQryNum;                      // 查询行数
};
struct MATRADEAPI CRspOptStateDeliHisField
{
	int           iQryPos;                      // 定位串
	LONGLONG     llSerialNo;                   // 流水序号
	int           iSettDate;                    // 清算日期
	int           iOccurDate;                   // 发生日期
	char          szOccurTime[32 + 1];          // 发生时间
	int           iComeInDate;                  // 到账日期
	int           iIntOrg;                      // 内部机构
	char          szTrdacct[10 + 1];            // 交易账户
	char          szSubacctCode[8 + 1];         // 交易账户子编码
	char          szOptTrdacct[18 + 1];         // 期权合约账户
	char          chTrdacctExcls;				// 交易账户类别
	char          chStkex;						// 交易市场
	char          szStkbd[2 + 1];               // 交易板块
	LONGLONG     llCustCode;                   // 客户代码
	char          szCustName[32 + 1];           // 客户姓名
	char          chCustCls;					// 客户类别
	char          szCustType[2 + 1];            // 客户类型
	LONGLONG     llCuacctCode;                 // 资产账户
	char          chCurrency;					// 货币代码
	int           iStkBiz;                     // 证券业务
	int           iStkBizAction;               // 证券业务行为
	char         szBizAmt[21 + 1];             // 业务金额LONGLONG->char[] 2015/10/21
	char         szFundBln[21 + 1];            // 资金当前余额LONGLONG->char[] 2015/10/21
	char         szFundAvl[21 + 1];            // 资金当前可用LONGLONG->char[] 2015/10/21
	char         szFundClrFrz[21 + 1];         // 冻结保证金LONGLONG->char[] 2015/10/21
	char         szFundClrUfz[21 + 1];         // 解冻保证金LONGLONG->char[] 2015/10/21
	LONGLONG     llOptUndlQty;                 // 交收标的数量
	char         szOptUndlCode[8 + 1];         // 标的代码
	char         szStampDuty[21+1];             // 印花税LONGLONG->char[] 2015/10/21
	char         szHandleFee[21+1];             // 经手费LONGLONG->char[] 2015/10/21
	char         szSecuReguFee[21+1];           // 证管费LONGLONG->char[] 2015/10/21
	char         szTrdRegFee[21+1];             // 交易规费LONGLONG->char[] 2015/10/21
	char         szClearingFee[21+1];           // 清算费LONGLONG->char[] 2015/10/21
	char         szVentureFee[21+1];            // 风险金LONGLONG->char[] 2015/10/21
	char         szTransFee[21+1];              // 过户费LONGLONG->char[] 2015/10/21
	char         szExeTrinFee[21+1];            // 行权过户费LONGLONG->char[] 2015/10/21
	char         szPaidinCom[21+1];             // 净手续费LONGLONG->char[] 2015/10/21
	char         szFeeAmt[21+1];                // 总费用LONGLONG->char[] 2015/10/21
	int           iBizCode;                     // 业务代码
	char          szBizName[32 + 1];            // 业务代码名称
	char          szRemark[128 + 1];            // 备注信息
};

//银衍转账流水Bank Derivative Tansaction History
struct MATRADEAPI CReqOptBankDeriTransHisField
{
	LONGLONG     llSerialNo;                   // 流水序号
	char          chCurrency;					// 货币代码
	LONGLONG     llCuacctCode;                 // 资产帐号
	LONGLONG     llCustCode;                   // 客户代码
	int           iExtOrg;                     // 外部机构
	int           iIntOrg;                     // 内部机构
	char          szCubsbTrdIds[64 + 1];        // 银衍业务标识
	char          szCubsbTrdStatuss[16 + 1];    // 银衍业务状态
	char          szCancelStatuss[16 + 1];      // 冲销状态
};
struct MATRADEAPI CRspOptBankDeriTransHisField
{
	LONGLONG     llSerialNo;                   // 流水序列号
	int           iSettDate;                    // 清算日期
	int           iOccurDate;                   // 发生日期
	char          szOccurTime[32 + 1];          // 发生时间
	int           iExtOrg;                     // 外部机构
	int           iIntOrg;                     // 内部机构
	LONGLONG     llCustCode;                   // 客户代码
	char          chUserType;					// 用户类型
	char          szCustName[32 + 1];           // 客户姓名
	LONGLONG     llCuacctCode;                 // 资产账户
	char          chCuacctAttr;					// 资产账户属性
	char          szBankAcct[32 + 1];           // 银行账户
	char          szBdmfAcct[32 + 1];           // 存管账户
	char          szIdType[2 + 1];              // 证件类型
	char          szIdCode[32 + 1];             // 证件号码
	char          chCurrency;					// 货币代码
	char          szCubsbTrdId[2 + 1];          // 银衍业务标识
	char          szBizAmt[21 + 1];             // 业务金额 LONGLONG->char[] 2015/10/21
	char          szFundBln[21 + 1];            // 资金当前余额 LONGLONG->char[] 2015/10/21
	char          szAuthData[64 + 1];           // 认证数据
	char          chCubsbTrdStatus;				// 银衍业务状态
	char          chCancelStatus;				 // 冲销标志
	char          chOriginalSn;					// 原流水序号
	LONGLONG     llCuacctLogSn;                // 记账流水序号
	int           iRpcSubsysSn;                // 子系统
	int           iIntMsgCode;                 // 内部调用信息代码
	char          szIntMsgText[256 + 1];        // 内部调用信息内容
	LONGLONG     llIntSerialNo;                // 内部调用流水序号
	int           iIntReqStime;                 // 内部调用请求时间
	int           iIntAnsStime;                 // 内部调用应答时间
	char          szExtMsgCode[256 + 1];        // 外部调用信息代码
	char          szExtMsgText[256 + 1];        // 外部调用信息内容
	char          szExtSerialNo[32 + 1];        // 外部调用流水序号
	int           iExtReqStime;                 // 外部调用请求时间
	int           iExtAnsStime;                 // 外部调用应答时间
	int           iCanceledTimes;              // 已冲销次数
	char          szLstCancelTime[256 + 1];     // 最后冲销时间
	LONGLONG     llOpUser;                     // 操作用户
	char          chOpRole;						// 操作用户角色
	char          szOpName[32 + 1];             // 操作用户姓名
	int           iOpOrg;                      // 操作机构
	char          szOpSite[32 + 1];             // 操作站点
	char          chChannel;					// 操作渠道
	char          szRemark[128 + 1];            // 备注信息
};

//银行余额Bank Balance
struct MATRADEAPI CReqOptBankBalaField
{
	char          szReqSn[32 + 1];              // 请求流水号
	char          chCurrency;					// 货币代码
	LONGLONG     llCuacctCode;                 // 资产账户
	int           iExtOrg;                     // 外部机构
	char          szFundAuthData[32 + 1];       // 资金认证数据
	char          szBankAuthData[32 + 1];       // 银行认证数据
	char          chEncryptType;         // 加密方式
	char          szEncryptKey[32 + 1];         // 加密因子
	char          szBankCustNum[200 + 1];       // 银行客户号
	char          szOpRemark[128 + 1];          // 操作备注
};
struct MATRADEAPI CRspOptBankBalaField
{
	LONGLONG     llAnsSn;                      // 流水序号
};

//密码修改
struct MATRADEAPI CReqOptChangePwdField
{
	LONGLONG llUserCode;				   //客户代码	USER_CODE	BIGINT	√	
	char	 chUseScope;				   //使用范围	USE_SCOPE	CHAR(1)	√	
	char     chAuthType;				   //认证类型	AUTH_TYPE	VARCHAR(1)	√	
	char     szOldAuthData[256+1];		   //旧密码	OLD_AUTH_DATA	VARCHAR(256)	√	
	char	 szNewAuthData[256+1];		   //新密码	NEW_AUTH_DATA	VARCHAR(256)	√	
	char     chEncryptType;				   //加密方式	ENCRYPT_TYPE	CHAR(1)	√	
	char     szEncryptKey[32+1];		   //加密因子	ENCRYPT_KEY	VARCHAR(32)	√	
	
};
struct MATRADEAPI CRspOptChangePwdField
{
	//None
};

//个股期权初始保证金 10312013
struct MATRADEAPI CReqOptIniMarginField
{
	LONGLONG llCuacctCode;		//资产账户	CUACCT_CODE	BIGINT	√	8920
	char     chCurrency;		//货币代码	CURRENCY	CHAR(1)	√	15
	char     szStkbd[2+1];		//交易板块	STKBD	CHAR(2)	√	625
	char     szTrdacct[10+1];	//证券账户	TRDACCT	VARCHAR(10)	√	448
	char     szOptNum[16+1];	//合约编码	OPT_NUM	VARCHAR(16)	√	9082
	LONGLONG llOrderQty;		//委托数量	ORDER_QTY	BIGINT	√	38

};
struct MATRADEAPI CRspOptIniMarginField
{
	LONGLONG llCustCode;			//客户代码	CUST_CODE	BIGINT	8902
	LONGLONG llCuacctCode;			//资产账户	CUACCT_CODE	BIGINT	8920
	char     chCurrency;			//货币代码	CURRENCY	CHAR(1)	15
	char     szStkbd[2+1];			//交易板块	STKBD	CHAR(2)	625
	char     szTrdacct[10+1];		//证券账户	TRDACCT	VARCHAR(10)	448
	char     szSubacctCode[8+1];	//证券账户子编码	SUBACCT_CODE	VARCHAR(8)	9099
	char     szOptTrdacct[18+1];	//期权合约账户	OPT_TRDACCT	VARCHAR(18)	9098
	char     szOptNum[16+1];		//合约编码	OPT_NUM	VARCHAR(16)	9082
	LONGLONG llOrderQty;			//委托数量	ORDER_QTY	BIGINT	38
	char     szSecuMargin[21+1];	//初始保证金(券商)	SECU_MARGIN	CMONEY	9086
	char     szStkexMargin[21+1];	//初始保证金(交易所)	STKEX_MARGIN	CMONEY	9087

};

//行权指派欠资
struct MATRADEAPI CReqOptExeDebtField
{
	LONGLONG llCustCode;	//客户代码	CUST_CODE	BIGINT	X	8902
	LONGLONG llCuacctCode;	//资产账户	CUACCT_CODE	BIGINT	X	8920

};
struct MATRADEAPI CRspOptExeDebtField
{
	LONGLONG llCustCode;		//客户代码	CUST_CODE	BIGINT	8902
	char     szCustName[32+1];	//客户姓名	CUST_NAME	VARCHAR(32)	8932
	LONGLONG llCuacctCode;		//资产账户	CUACCT_CODE	BIGINT	8920
	char     chCurrency;        //货币代码	CURRENCY	CHAR(1)	15
	int      iIntOrg;			//内部机构	INT_ORG	SMALLINT	8911
	char     szFundPrebln[21+1];	//资金昨日余额	FUND_PREBLN	CMONEY	8860
	char     szFundBln[21+1];		//资金余额	FUND_BLN	CMONEY	8984
	char     szFundAvl[21+1];		//资金可用金额	FUND_AVL	CMONEY	8861
	char	 szExeDueAmt[21+1];		//行权应付资金	EXE_DUE_AMT	CMONEY	8862
	char	 szExeLackAmt[21+1];	//行权欠资金额	EXE_LACK_AMT	CMONEY	9086
};

//行权指派欠券
 struct MATRADEAPI CReqOptExeStkDebtField
 {
	LONGLONG llCustCode;			//客户代码	CUST_CODE	BIGINT	X	8902
	LONGLONG llCuacctCode;			//资产账户	CUACCT_CODE	BIGINT	X	8920
	char     szStkbd[2+1]; 			//交易板块	STKBD	CHAR(2)	√	625
	char	 szTrdacct[10+1];		 //交易账户	TRDACCT	VARCHAR(10)	√	448
	char     szOptUndlCode[8+1];	 //标的证券代码	OPT_UNDL_CODE	VARCHAR(8)	X	9090

 };
 struct MATRADEAPI CRspOptExeStkDebtField
 {
	LONGLONG llCustCode;		 //客户代码	CUST_CODE	BIGINT	8902
	char     szCustName[32+1];	 //客户姓名	CUST_NAME	VARCHAR(32)	8932
	LONGLONG llCuacctCode;		 //资产账户	CUACCT_CODE	BIGINT	8920
	char     chCurrency;    	 //货币代码	CURRENCY	CHAR(1)	15
	int      iIntOrg;			 //内部机构	INT_ORG	SMALLINT	8911
	char     szStkbd[2+1];		 //交易板块	STKBD	CHAR(2)	625
	char     szTrdacct[10+1];	 //交易账户	TRDACCT	VARCHAR(10)	448
	char	 szOptUndlCode[8+1]; //标的证券代码	OPT_UNDL_CODE	VARCHAR(8)	9090
	char     szOptUndlName[16+1];//标的证券名称	OPT_UNDL_NAME	VARCHAR(16)	9083
	LONGLONG llOptUndlAvl;   	 //标的证券可用	OPT_UNDL_AVL	BIGINT	9091
	LONGLONG llExeDueQty;   	 //行权应付数量	EXE_DUE_QTY	BIGINT	8862
	LONGLONG llExeLackQty;  	 //行权欠券数量	EXE_LACK_QTY	BIGINT	9087

 };
 //行权申报
 struct MATRADEAPI CReqOptDeclareExeField
 {
 
 };
 struct MATRADEAPI CRspOptDeclareExeField
 {
 
 };
 //自动行权
 struct MATRADEAPI CReqOptAutoExeField
 {
 
 };
 struct MATRADEAPI CRspOptAutoExeField
 {
 
 };
 //客户风险度10313011
 struct MATRADEAPI CReqOptRiskLvlField
 {
	LONGLONG llCuacctCode;		 //资产账户	CUACCT_CODE	BIGINT	√	8920
	char	 chCurrency;		 //货币代码	CURRENCY	CHAR(1)	√	15
	char	 szStkbd[2+1];	   	 //交易板块	STKBD	CHAR(2)	X	625
	char	 chValueFlag;   	 //取值标志	VALUE_FLAG	CHAR(1)	X	9080

 };
 struct MATRADEAPI CRspOptRiskLvlField
 {
	LONGLONG llCustCode;			    //客户代码	CUST_CODE	BIGINT	8902
	LONGLONG llCuacctCode;			    //资产账户	CUACCT_CODE	BIGINT	8920
	char     chCurrency;				//货币代码	CURRENCY	CHAR(1)	15
	int      iIntOrg;					//内部机构	INT_ORG	SMALLINT	8911
	char     szFundBln[21+1];			//资金余额	FUND_BLN	CMONEY	8984
	char     szDueAddAmt[21+1];			//应补资金	DUE_ADD_AMT	CMONEY	9095
	char     szFundAvl[21+1];			//资金可用金额	FUND_AVL	CMONEY	8861
	char     szFundAvlRlt[21+1];		//实时可用金额	FUND_AVL_RLT	CMONEY	8862
	char     szStkexFundAvl[21+1];		//可用金额(交易所)	STKEX_FUND_AVL	CMONEY	8863
	char     szStkexFundAvlRlt[21+1];	 //实时可用金额(交易所)	STKEX_FUND_AVL_RLT	CMONEY	8864
	char     szRiskValue[8+1];			//风险率	RISK_VALUE	CRATE	9085
	char     szRiskValueRlt[8+1];		 //实时风险率	RISK_VALUE_RLT	CRATE	9086
	char     szStkexRiskValue[8+1];		 //风险率(交易所)	STKEX_RISK_VALUE	CRATE	9087
	char     szStkexRiskValueRlt[8+1];	 //实时风险率(交易所)	STKEX_RISK_VALUE_RLT	CRATE	9089
	char     szMarginUsed[21+1];		//占用保证金	MARGIN_USED	CMONEY	9041
	char     szMarginUsedRlt[21+1];		//实时占用保证金	MARGIN_USED_RLT	CMONEY	9042
	char     szStkexMagUsed[21+1];		//占用保证金(交易所)	STKEX_MAG_USED	CMONEY	9043
	char     szStkexMagUsedRlt[21+1];	 //实时占用保证金(交易所)	STKEX_MAG_USED_RLT	CMONEY	9044
	char     szHedgedMargin[21+1];		//对冲后保证金	HEDGED_MARGIN	CMONEY	9045
	char     szHedgedMarginRlt[21+1];	 //对冲后实时保证金	HEDGED_MARGIN_RLT	CMONEY	9046
	char     szStkexHedgedMag[21+1];	 //对冲后保证金(交易所)	STKEX_HEDGED_MAG	CMONEY	9047
	char     szStkexHedgedMagRlt[21+1];	 //对冲后实时保证金(交易所)	STKEX_HEDGED_MAG_RLT	CMONEY	9048

 };

 //-------------------------------10312011:可锁定股份查询------------------------------------
 struct MATRADEAPI CReqOptCanLockStkField
 {
   LONGLONG      llCustCode;                 // 客户代码
   LONGLONG      llCuacctCode;               // 资产账户
   char          szStkbd[2 + 1];             // 交易板块
   char          szTrdacct[10 + 1];          // 证券账户
 };

 struct MATRADEAPI CRspOptCanLockStkField
 {
   char          chStkex;                    // 交易市场
   char          szStkbd[2 + 1];             // 交易板块
   char          szTrdacct[10 + 1];          // 证券账户
   char          szSubacctCode[8 + 1];       // 证券账户子编码
   char          szStkCode[8 + 1];           // 证券代码
   LONGLONG      llOrderQty;                 // 可委托数量
 };

//-------------------------------10312019:股票期权行权指令合并申报委托--------------------------
struct MATRADEAPI CReqOptCombExeField
{
  LONGLONG        llCustCode;                 // 客户代码
  LONGLONG        llCuacctCode;               // 资产账户 
  int             iIntOrg;                    // 内部机构 
  char            szStkbd[2 + 1];             // 交易板块 字典[STKBD]
  char            szTrdacct[20 + 1];          // 证券账户 
  LONGLONG        llOrderQty;                 // 委托数量 
  char            szLeg1Num[16 + 1];          // 成分一合约编码 
  char            szLeg2Num[16 + 1];          // 成分二合约编码 
  int             iStkBiz;                    // 证券业务 字典[STK_BIZ]
  int             iStkBizAction;              // 证券业务行为 字典[STK_BIZ_ACTION]，默认送100
  char            szStkpbu[8 + 1];            // 交易单元 
  int             iOrderBsn;                  // 委托批号 
  char            szClientInfo[256 + 1];      // 终端信息 包括硬盘号\CPU\机器名等
  char            chSecurityLevel;            // 安全手段 0:无安全 1:校验票据 2:校验密码
  char            szSecurityInfo[256 + 1];    // 安全信息 安全手段为校验票据则需填写票据 安全手段为密码则需填写交易密码密文
  char            szOrderIdEx[64 + 1];        // 外部合同序号 此序号为外部传入，期权系统不做任何处理
  char            chEncryptType;              // 加密方式 当安全手段为2：校验密码时，为必填入参。 加密方式: ‘0’:金证KBSS系统加密方式 ‘1’:金证Win版集中交易加密方式 ‘2’:金证Unix版集中交易加密方式 ‘3’:外部重加密方式 ‘4’:外部加密方式 说明：该入参根据接入券商要求填写，默认值为0。 外部重加密方式’3’：使用非金证加密函数将密码明文加密为密文后，然后使用金证公司提供的通信加密函数kbss_comencrypt对密文再一次加密。 外部加密方式’4’： 使用非金证加密函数将密码明文加密为密文后作为入参。
  char            szEncryptKey[32 + 1];       // 加密因子 当安全手段为2：校验密码时，为必填入参。 加密因子可以填写为资产账户：CUACCT_CODE参数值
};

struct MATRADEAPI CRspOptCombExeField
{
  int             iOrderBsn;                  // 委托批号
  char            szOrderId[10 + 1];          // 合同序号 
  LONGLONG        llCuacctCode;               // 资产账户 
  LONGLONG        llOrderQty;                 // 委托数量 
  char            szStkpbu[8 + 1];            // 交易单元 
  char            szStkbd[2 + 1];             // 交易板块 字典[STKBD]
  char            szTrdacct[20 + 1];          // 证券账户 
  char            szSubacctCode[8 + 1];       // 证券账户子编码 
  char            szOptTrdacct[28 + 1];       // 期权合约账户 
  char            szLeg1Num[16 + 1];          // 成分一合约编码 
  char            szLeg2Num[16 + 1];          // 成分二合约编码 
  int             iStkBiz;                    // 证券业务 字典[STK_BIZ]
  int             iStkBizAction;              // 证券业务行为 字典[STK_BIZ_ACTION]
  char            szOrderIdEx[64 + 1];        // 外部合同序号 
};

//-------------------------------10313036:行权指令合并申报成份合约查询--------------------------
struct MATRADEAPI CReqOptQryCombExeLegNumField
{
  LONGLONG        llCustCode;                 // 客户代码 
  LONGLONG        llCuacctCode;               // 资产账户 
  char            szStkbd[2 + 1];             // 交易板块 字典[STKBD]
  char            szTrdacct[20 + 1];          // 交易账户 
  char            szStkpbu[8 + 1];            // 交易单元 深圳市场必送，上海市场可不送
  char            szLeg1Num[16 + 1];          // 成份一合约编码 送合并申报的其中一个合约编码
  char            chQueryFlag;                // 查询方向 0:向后取数据 1:向前取数据 其他全部返回
  char            szQryPos[32 + 1];           // 定位串 
  int             iQryNum;                    // 查询行数 
};

struct MATRADEAPI CRspOptQryCombExeLegNumField
{
  char            szQryPos[32 + 1];           // 定位串 
  LONGLONG        llCustCode;                 // 客户代码 
  LONGLONG        llCuacctCode;               // 资产账户 
  int             iIntOrg;                    // 内部机构 
  char            chStkex;                    // 交易市场 字典[STKEX]
  char            szStkbd[2 + 1];             // 交易板块 字典[STKBD]
  char            szStkpbu[8 + 1];            // 交易单元 
  char            szTrdacct[20 + 1];          // 证券账户 
  char            szLeg1Num[16 + 1];          // 成份一合约编码 
  char            szLeg1Code[32 + 1];         // 成份一合约代码 
  char            szLeg1Name[32 + 1];         // 成份一合约简称 
  char            chLeg1Type;                 // 成份一合约类型 字典[OPT_TYPE]
  char            chLeg1Side;                 // 成份一持仓方向 字典[OPT_SIDE]
  LONGLONG        llLeg1Unit;                 // 成份一合约单位 
  int             iLeg1EndDate;               // 成份一最后交易日 
  int             iLeg1ExerciseDate;          // 成份一期权行权日 
  int             iLeg1ExpireDate;            // 成份一期权到期日 
  char            szLeg1ExercisePrice[21 + 1];// 成份一行权价 
  char            szLeg2Num[16 + 1];          // 成分二合约编码 成分一、成分二可行权指令合并申报
  char            szLeg2Code[32 + 1];         // 成分二合约代码 
  char            szLeg2Name[32 + 1];         // 成分二合约简称 
  char            chLeg2Type;                 // 成分二合约类型 字典[OPT_TYPE]
  char            chLeg2Side;                 // 成分二持仓方向 字典[OPT_SIDE]
  LONGLONG        llLeg2Unit;                 // 成分二合约单位 
  int             iLeg2EndDate;               // 成份二最后交易日 
  int             iLeg2ExerciseDate;          // 成分二期权行权日 
  int             iLeg2ExpireDate;            // 成分二期权到期日 
  char            szLeg2ExercisePrice[21 + 1];// 成分二行权价 
  char            szOptUndlCode[8 + 1];       // 标的证券代码 
  char            szOptUndlName[16 + 1];      // 标的证券名称 
};

//-------------------------------10313027:股票期权当日委托查询[优化]--------------------------
struct MATRADEAPI CReqOptQryCurrDayOrderExField
{
  LONGLONG        llCuacctCode;               // 资产账户 
  char            chQueryFlag;                // 查询方向 0:向后取数据 1:向前取数据 其他全部返回
  char            szQryPos[32 + 1];           // 定位串 首页查询，该字段不送值； 翻页查询送上次查询结果中最后一条记录的QRY_POS
  int             iQryNum;                    // 查询行数 
};

struct MATRADEAPI CRspOptQryCurrDayOrderExField
{
  char            szQryPos[32 + 1];           // 定位串 
  char            szOrderTime[25 + 1];        // 委托时间 
  char            szOrderId[10 + 1];          // 合同序号 
  char            chOrderStatus;              // 委托状态 
  int             iIntOrg;                    // 内部机构 
  LONGLONG        llCustCode;                 // 客户代码 
  LONGLONG        llCuacctCode;               // 资产账户 
  char            szStkbd[2 + 1];             // 交易板块 字典[STKBD]
  char            szStkpbu[8 + 1];            // 交易单元 
  char            szTrdacct[20 + 1];          // 证券账户 
  char            szSubacctCode[8 + 1];       // 证券账户子编码 
  char            szOptTrdacct[28 + 1];       // 期权合约账户 
  int             iStkBiz;                    // 证券业务 
  int             iStkBizAction;              // 证券业务行为 
  char            szOptNum[16 + 1];           // 合约编码 
  char            szOptName[32 + 1];          // 合约简称 
  char            szCombNum[16 + 1];          // 组合编码 
  char            szCombStraCode[16 + 1];     // 组合策略代码 
  char            szLeg1Num[16 + 1];          // 成分一合约编码 
  char            szLeg2Num[16 + 1];          // 成分二合约编码 
  char            szLeg3Num[16 + 1];          // 成分三合约编码 
  char            szLeg4Num[16 + 1];          // 成分四合约编码 
  char            szOrderPrice[21 + 1];       // 委托价格 
  LONGLONG        llOrderQty;                 // 委托数量 
  char            szOrderAmt[21 + 1];         // 委托金额 
  LONGLONG        llWithdrawnQty;             // 已撤单数量 
  LONGLONG        llMatchedQty;               // 已成交数量 
  char            chIsWithdraw;               // 撤单标志 
  char            chIsWithdrawn;              // 已撤单标志 
  char            szOptUndlCode[8 + 1];       // 标的证券代码 
};

//-------------------------------10313028:股票期权当日成交查询[优化]--------------------------
struct MATRADEAPI CReqOptQryCurrDayFillExField
{
  LONGLONG        llCuacctCode;               // 资产账户 
  char            chQueryFlag;                // 查询方向 0:向后取数据 1:向前取数据 其他全部返回
  char            szQryPos[32 + 1];           // 定位串 首页查询，该字段不送值； 翻页查询送上次查询结果中最后一条记录的QRY_POS
  int             iQryNum;                    // 查询行数 
};

struct MATRADEAPI CRspOptQryCurrDayFillExField
{
  char            szQryPos[32 + 1];           // 定位串 
  int             iTrdDate;                   // 交易日期 
  char            szMatchedTime[8 + 1];       // 成交时间 
  char            szOrderId[10 + 1];          // 合同序号 
  LONGLONG        llCustCode;                 // 客户代码 
  LONGLONG        llCuacctCode;               // 资产账户 
  char            szStkbd[2 + 1];             // 交易板块 字典[STKBD]
  char            szStkpbu[8 + 1];            // 交易单元 
  char            szTrdacct[20 + 1];          // 证券账户 
  char            szSubacctCode[8 + 1];       // 证券账户子编码 
  char            szOptTrdacct[28 + 1];       // 期权合约账户 
  int             iStkBiz;                    // 证券业务 
  int             iStkBizAction;              // 证券业务行为 
  char            szOwnerType[3 + 1];         // 订单所有类型 
  char            szOptNum[16 + 1];           // 合约编码 
  char            szOptName[32 + 1];          // 合约简称 
  char            szCombNum[16 + 1];          // 组合编码 
  char            szCombStraCode[16 + 1];     // 组合策略代码 
  char            szLeg1Num[16 + 1];          // 成分一合约编码 
  char            szLeg2Num[16 + 1];          // 成分二合约编码 
  char            szLeg3Num[16 + 1];          // 成分三合约编码 
  char            szLeg4Num[16 + 1];          // 成分四合约编码 
  char            szOptUndlCode[8 + 1];       // 标的证券代码 
  char            szOrderPrice[21 + 1];       // 委托价格 
  LONGLONG        llOrderQty;                 // 委托数量 
  char            chIsWithdraw;               // 撤单标志 
  char            chMatchedType;              // 成交类型 
  char            szMatchedSn[16 + 1];        // 成交编号 
  char            szMatchedPrice[21 + 1];     // 成交价格 
  char            szMatchedQty[21 + 1];       // 成交数量 
  char            szMatchedAmt[21 + 1];       // 成交金额 
  char            szMatchedFee[21 + 1];       // 成交费用 
};

//-------------------------------10313032:可用资金查询[优化]--------------------------
struct MATRADEAPI CReqOptQryExpendableFundExField
{
  LONGLONG        llCuacctCode;               // 资产账户 
  char            chCurrency;                 // 货币代码 字典[CURRENCY]
};

struct MATRADEAPI CRspOptQryExpendableFundExField
{
  LONGLONG        llCustCode;                 // 客户代码 
  LONGLONG        llCuacctCode;               // 资产账户 
  char            chCurrency;                 // 货币代码 
  char            szFundPrebln[21 + 1];       // 资金昨日余额 
  char            szFundBln[21 + 1];          // 资金余额 
  char            szFundAvl[21 + 1];          // 资金可用金额 
  char            szFundTrdBln[21 + 1];       // 资金交易轧差金额 
  char            chFundStatus;               // 资金状态 字典[FUND_STATUS]
};

//-------------------------------10313033:可取资金查询[优化]--------------------------
struct MATRADEAPI CReqOptQryDrawFundExField
{
  LONGLONG        llCuacctCode;               // 资产账户 
  char            chCurrency;                 // 货币代码 字典[CURRENCY]
};

struct MATRADEAPI CRspOptQryDrawFundExField
{
  LONGLONG        llCustCode;                 // 客户代码 
  LONGLONG        llCuacctCode;               // 资产账户 
  char            chCurrency;                 // 货币代码 
  char            szFundBln[21 + 1];          // 资金余额 
  char            szFundAvl[21 + 1];          // 资金可用金额 
  char            szFundDraw[21 + 1];         // 资金可取金额 
};

//-------------------------------10313034:可用合约资产查询[优化]--------------------------
struct MATRADEAPI CReqOptQryExpendableCuExField
{
  LONGLONG        llCustCode;                 // 客户代码 
  LONGLONG        llCuacctCode;               // 资产账户 
  char            chQueryFlag;                // 查询方向 0:向后取数据 1:向前取数据 其他全部返回
  char            szQryPos[32 + 1];           // 定位串 
  int             iQryNum;                    // 查询行数 
};

struct MATRADEAPI CRspOptQryExpendableCuExField
{
  char            szQryPos[32 + 1];           // 定位串 
  LONGLONG        llCustCode;                 // 客户代码 
  LONGLONG        llCuacctCode;               // 资产账户 
  int             iIntOrg;                    // 内部机构 
  char            szStkbd[2 + 1];             // 交易板块 字典[STKBD]
  char            szStkpbu[8 + 1];            // 交易单元 
  char            szTrdacct[20 + 1];          // 交易账户 
  char            szSubacctCode[8 + 1];       // 证券账户子编码 
  char            szOptTrdacct[28 + 1];       // 期权合约账户 
  char            szOptNum[16 + 1];           // 合约编码 
  char            szOptName[32 + 1];          // 合约简称 
  char            chOptType;                  // 合约类型 字典[OPT_TYPE]
  char            chOptSide;                  // 持仓方向 
  char            chOptCvdFlag;               // 备兑标志 0-非备兑合约 1-备兑合约
  LONGLONG        llOptPrebln;                // 合约昨日余额 
  LONGLONG        llOptBln;                   // 合约余额 
  LONGLONG        llOptAvl;                   // 合约可用数量 
  LONGLONG        llOptTrdBln;                // 合约交易轧差数量 
  LONGLONG        llCombedQty;                // 已组合合约数量 参与组合的期权合约持仓数量
  char            szCostPrice[21 + 1];        // 合约成本价 
};

END_NAMESPACE_MACLI

#endif  //__MA_CLI_OPT_TRADE_API_STRUCT_H__