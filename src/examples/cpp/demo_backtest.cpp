#include <iostream>
#include <vector>
#include <map>
#include <cstdint>

// ===================== 基础数据定义 =====================
using TimestampUs = uint64_t;
using Price = double;
using Volume = int;

// 逐笔Tick盘口数据
struct Tick {
    TimestampUs ts;
    Price bid;    // 买一价
    Volume bid_vol;
    Price ask;    // 卖一价
    Volume ask_vol;
};

// 订单类型
enum class OrderType {
    MARKET,  // 市价
    LIMIT    // 限价
};
// 买卖方向
enum class Side { BUY, SELL };

// 委托订单
struct Order {
    uint64_t order_id;
    Side side;
    OrderType type;
    Price price;
    Volume vol;       // 剩余未成交量
};

// ===================== 订单簿(撮合核心) =====================
// buy: key=价格(从高到低), sell: key=价格(从低到高)
using BuyBook = std::map<Price, std::vector<Order>, std::greater<Price>>;
using SellBook = std::map<Price, std::vector<Order>>;

class OrderBook {
public:
    BuyBook buy_book;
    SellBook sell_book;

    // 挂限价单进入订单簿
    void add_limit_order(const Order& ord) {
        if(ord.side == Side::BUY) {
            buy_book[ord.price].push_back(ord);
        } else {
            sell_book[ord.price].push_back(ord);
        }
    }
};

// ===================== 回测引擎核心 =====================
class BacktestEngine {
public:
    OrderBook ob;
    double cash = 100000.0;    // 账户现金
    int pos = 0;               // 持仓，正多负空
    uint64_t oid_inc = 1;      // 自增订单号

    // 策略回调：收到Tick后生成委托，由用户填充策略逻辑
    using StrategyFunc = std::vector<Order>(*)(const Tick&, BacktestEngine*);
    StrategyFunc strategy = nullptr;

    // 成交回调：更新资金+持仓
    void fill_order(Side side, Price exec_price, Volume vol) {
        double money = exec_price * vol;
        if(side == Side::BUY) {
            cash -= money;
            pos += vol;
        } else {
            cash += money;
            pos -= vol;
        }
        std::cout << "[成交] 方向:" << (side==Side::BUY?"多":"空")
                  << " 价:" << exec_price << " 量:" << vol
                  << " 现金:" << cash << " 持仓:" << pos << "\n";
    }

    // 撮合：新Tick到来，先撮合已挂限价单
    void match(const Tick& tick) {
        // 1. 撮合买单：限价买单价格 >= 当前卖一，即可成交
        while(!ob.buy_book.empty()) {
            auto& top_buy = ob.buy_book.begin()->second;
            Price b_price = ob.buy_book.begin()->first;
            if(b_price < tick.ask) break; // 买单价格不够，停止撮合

            // 逐个成交
            for(auto it = top_buy.begin(); it != top_buy.end(); ) {
                Volume exec_vol = std::min(it->vol, tick.ask_vol);
                fill_order(Side::BUY, tick.ask, exec_vol);
                it->vol -= exec_vol;
                if(it->vol <= 0) it = top_buy.erase(it);
                else ++it;
            }
            if(top_buy.empty()) ob.buy_book.erase(ob.buy_book.begin());
        }

        // 2. 撮合卖单：限价卖单价格 <= 当前买一，即可成交
        while(!ob.sell_book.empty()) {
            auto& top_sell = ob.sell_book.begin()->second;
            Price s_price = ob.sell_book.begin()->first;
            if(s_price > tick.bid) break;

            for(auto it = top_sell.begin(); it != top_sell.end(); ) {
                Volume exec_vol = std::min(it->vol, tick.bid_vol);
                fill_order(Side::SELL, tick.bid, exec_vol);
                it->vol -= exec_vol;
                if(it->vol <= 0) it = top_sell.erase(it);
                else ++it;
            }
            if(top_sell.empty()) ob.sell_book.erase(ob.sell_book.begin());
        }
    }

    // 处理单条Tick【标准时序：更新盘口→撮合→策略下单】
    void on_tick(const Tick& tick) {
        // Step1：用最新Tick盘口撮合挂单
        match(tick);

        // Step2：策略基于当前盘口生成委托
        if(!strategy) return;
        std::vector<Order> orders = strategy(tick, this);

        // Step3：遍历新订单，市价立即成交、限价挂簿
        for(auto& ord : orders) {
            ord.order_id = oid_inc++;
            if(ord.type == OrderType::MARKET) {
                // 市价买单以卖一成交，市价卖单以买一成交
                if(ord.side == Side::BUY) {
                    fill_order(Side::BUY, tick.ask, ord.vol);
                } else {
                    fill_order(Side::SELL, tick.bid, ord.vol);
                }
            } else {
                ob.add_limit_order(ord);
            }
        }
    }
};

// ===================== 用户策略实现示例 =====================
// 简单策略：买一大于某个阈值就市价开多
std::vector<Order> demo_strategy(const Tick& tick, BacktestEngine* eng) {
    std::vector<Order> res;
    static bool opened = false;
    if(!opened && tick.bid < 100.0) {
        res.push_back({0, Side::BUY, OrderType::MARKET, tick.ask, 1});
        opened = true;
    }
    return res;
}

// ===================== 回放入口 =====================
int main() {
    BacktestEngine engine;
    engine.strategy = demo_strategy;

    // 模拟历史Tick序列，按时间升序
    std::vector<Tick> tick_list = {
        {1000, 100.5, 10, 100.6, 8},
        {2000, 99.9, 12, 100.1, 5},
        {3000, 99.8, 6, 99.95, 9}
    };

    // 逐条时序回放
    for(auto& t : tick_list) {
        std::cout << "\n[Tick] ts:" << t.ts
                  << " bid:" << t.bid << " ask:" << t.ask << "\n";
        engine.on_tick(t);
    }

    std::cout << "\n回测结束 最终资金:" << engine.cash << " 持仓:" << engine.pos << std::endl;
    return 0;
}