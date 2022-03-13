#ifndef _QUOTE_MSG_H_
#define _QUOTE_MSG_H_

#include <cstdint>

#pragma pack(1)

typedef enum QuoteMsgType{
    market_data = 1,
    order_book,
    tick_by_tick
}quote_msg_type_t;

typedef enum ExchangeType{
    sse = 1,
    szse
}exchange_type_t;

typedef enum DataType{
    stock = 1,
    option
}data_type_t;

typedef enum TBTDataType{
    entrust = 1,
    trade
}tbt_data_type_t;

typedef struct ExStockMarketData {
    ///委托买入总量(SH,SZ)
    int64_t             TotalBidQty;
    ///委托卖出总量(SH,SZ)
    int64_t             TotalAskQty;
    ///加权平均委买价格(SH,SZ)
    double              MABidPrice;
    ///加权平均委卖价格(SH,SZ)
    double              MAAskPrice;
    ///债券加权平均委买价格(SH)
    double              MABondBidPrice;
    ///债券加权平均委卖价格(SH)
    double              MABondAskPrice;
    ///债券到期收益率(SH)
    double              YieldToMaturity;
    ///基金实时参考净值(SH,SZ)
    double              Iopv;
    ///ETF申购笔数(SH)
    int32_t             ETFBuyCount;
    ///ETF赎回笔数(SH)
    int32_t             ETFSellCount;
    ///ETF申购数量(SH)
    double              ETFBuyQty;
    ///ETF申购金额(SH)
    double              ETFBuyMoney;
    ///ETF赎回数量(SH)
    double              ETFSellQty;
    ///ETF赎回金额(SH)
    double              ETFSellMoney;
    ///权证执行的总数量(SH)
    double              TotalWarrantExecQty;
    ///权证跌停价格（元）(SH)
    double              WarrantLowerPrice;
    ///权证涨停价格（元）(SH)
    double              WarrantUpperPrice;
    ///买入撤单笔数(SH)
    int32_t             CancelBuyCount;
    ///卖出撤单笔数(SH)
    int32_t             CancelSellCount;
    ///买入撤单数量(SH)
    double              CancelBuyQty;
    ///卖出撤单数量(SH)
    double              CancelSellQty;
    ///买入撤单金额(SH)
    double              CancelBuyMoney;
    ///卖出撤单金额(SH)
    double              CancelSellMoney;
    ///买入总笔数(SH)
    int64_t             TotalBuyCount;
    ///卖出总笔数(SH)
    int64_t             TotalSellCount;
    ///买入委托成交最大等待时间(SH)
    int32_t             DurationAfterBuy;
    ///卖出委托成交最大等待时间(SH)
    int32_t             DurationAfterSell;
    ///买方委托价位数(SH)
    int32_t             NumBidOrders;
    ///卖方委托价位数(SH)
    int32_t             NumAskOrders;
    ///基金T-1日净值(SZ)
    double              PreIopv;
}ex_stock_market_data_t;

typedef struct ExOptionMarketData {
    ///昨日持仓量(张)(目前未填写)
    int64_t             PreTotalLongPosition;
    ///持仓量(张)
	int64_t	            TotalLongPosition;
    ///昨日结算价
    double	            PreSettlementPrice;
    ///今日结算价
	double	            SettlementPrice;

    ///波段性中断参考价(SH)
    double              AuctionPrice;
    ///波段性中断集合竞价虚拟匹配量(SH)
    int64_t             AuctionQty;
    ///最近询价时间(SH)
    int64_t             LastEnquiryTime;
}ex_option_market_data_t;

typedef struct MarketData{
    ///交易所
    exchange_type_t     Exchange;
    ///合约
    char                Instrument[16];
    /// 时间，格式为YYYYMMDDHHMMSSsss
    int64_t             DateTime;
    ///最新价
    double              LastPrice;
    ///数量，为总成交量（单位股，与交易所一致）
    int64_t	            Quantity;
    ///成交金额，为总成交金额（单位元，与交易所一致）
    double	            Turnover;
    ///十档申买价
    double              BidPrice[10];
    ///十档申卖价
    double	            AskPrice[10];
    ///十档申买量
    int64_t	            BidQuantity[10];
    ///十档申卖量
    int64_t	            AskQuantity[10];
    ///成交笔数
    int64_t             TradesCount;
	///最高价
	double	            HighPrice;
	///最低价
	double	            LowPrice;
    ///
    double              AveragePrice;
	///昨收盘
	double	            PreClosePrice;
	///今开盘
	double	            OpenPrice;
    ///今收盘
    double	            ClosePrice;
	///涨停价
	double	            UpperLimitPrice;
	///跌停价
	double              LowerLimitPrice;
    ///stock or option
    data_type_t         DataType;
    ///数据
    union {
        ex_stock_market_data_t  ExStockMarketData;
        ex_option_market_data_t ExOptionMarketData;
    };
}market_data_t;

typedef struct OrderBook
{
    ///交易所
    exchange_type_t     Exchange;
    ///合约
    char                Instrument[16];
    /// 时间，格式为YYYYMMDDHHMMSSsss
    int64_t             DateTime;
    ///最新价
    double              LastPrice;
    ///数量，为总成交量（单位股，与交易所一致）
    int64_t	            Quantity;
    ///成交金额，为总成交金额（单位元，与交易所一致）
    double	            Turnover;
    ///十档申买价
    double              BidPrice[10];
    ///十档申卖价
    double	            AskPrice[10];
    ///十档申买量
    int64_t	            BidQuantity[10];
    ///十档申卖量
    int64_t	            AskQuantity[10];
    ///成交笔数
    int64_t             TradesCount;
}order_book_t;

typedef struct TickByTickEntrustData{
    ///'1':买; '2':卖; 'G':借入; 'F':出借
    char                Direction;
    ///订单类别: '1': 市价; '2': 限价; 'U': 本方最优
    char                OrderType;
}tbt_entrust_data_t;

typedef struct TickByTickTradeData
{
    ///成交金额(仅适用上交所)
    double              Money;
    ///买方订单号
    int64_t             BidNo;
    ///卖方订单号
    int64_t             AskNo;
    /// SH: 内外盘标识('B':主动买; 'S':主动卖; 'N':未知)
    /// SZ: 成交标识('4':撤; 'F':成交)
    char                TradeFlag;
}tbt_trade_data_t;

typedef struct TickByTick
{
    ///交易所
    exchange_type_t     Exchange;
    ///合约
    char                Instrument[16];
    /// 时间，格式为YYYYMMDDHHMMSSsss
    int64_t             DateTime;
    ///频道代码
    int32_t             ChannelNo;
    ///委托序号(在同一个channel_no内唯一，从1开始连续)
    int64_t             SeqNo;
    ///成交价格
    double              Price;
    ///成交量
    int64_t             Quantity;
    /// entrust or trade
    tbt_data_type_t     DataType;
    ///
    union{
        tbt_entrust_data_t  EntrustData;
        tbt_trade_data_t    TradeData;
    };
}tick_by_tick_t;


typedef struct QuoteMsg
{
    quote_msg_type_t msg_type;
    union
    {
        market_data_t md;
        order_book_t ob;
        tick_by_tick_t tbt;
    };
}quote_msg_t;

#pragma pack()

#endif
