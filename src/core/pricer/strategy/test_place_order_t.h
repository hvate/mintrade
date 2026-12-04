/*
 * 2026 Hvate
 * All rights reserved.
 *
 * test_place_order_t — 手工/冒烟用下单探针：订阅 trade_symbol，在盘口区间内循环发限价单。
 *
 * 从 strategy_info.conf 读 trade_symbol，经 Ss 订阅行情后由 recv(PUB_MKT) 驱动 place_order。
 * 用于验证 Ts 准入规则链、ORD_STS 回报与合约元数据解析，非 regression 策略。
 */
#ifndef __PLOUTUS_PRICER_STRATEGY_TEST_PLACE_ORDER_T__
#define __PLOUTUS_PRICER_STRATEGY_TEST_PLACE_ORDER_T__

#include "strategy_stat_t.h"
#include "protobuf/order_t.pb.h"
#include "ploutus/protobuf/msg_t.h"
#include "ploutus/signal/signal_t.h"
#include "protobuf/market_data_t.pb.h"
#include "ploutus/interface/sender_i.h"
#include "ploutus/interface/receptor_i.h"

namespace ploutus
{
    namespace pricer
    {
        namespace strategy
        {
            class test_place_order_t : public ploutus::i::receptor_i, public std::enable_shared_from_this<test_place_order_t>
            {

                public:
                    static std::shared_ptr<test_place_order_t> new_test_place_order(std::shared_ptr<ploutus::i::sender_i> trade_server, std::shared_ptr<ploutus::i::sender_i> signal_server);

                    ~test_place_order_t(void);
                    test_place_order_t(const test_place_order_t&) = delete;
                    test_place_order_t& operator = (const test_place_order_t&) = delete;

                    void init(const std::string& strategy_name);
                    virtual void recv(const ploutus::protobuf::msg_t& msg) override final;

                private:
                    void place_order(int volume, double price);
                    void subscribe_symbol(const std::string& symbol);
                    void order_update(const ploutus::protobuf::order_result_t order_result);

                private:
                    test_place_order_t(std::shared_ptr<i::sender_i> trade_server, std::shared_ptr<i::sender_i> signal_server);

                private:
                    int count_;                                           // 已发单计数；驱动循环下单
                    double max_price_;                                    // 盘口区间上界；定价钳制
                    double min_price_;                                    // 盘口区间下界
                    std::string contract_;                                // strategy_info.conf trade_symbol
                    std::weak_ptr<ploutus::i::sender_i> signal_server_;   // SUB_SYM；weak 避免循环引用
                    std::shared_ptr<ploutus::i::sender_i> trade_server_;  // PLC_ORD 出口
            };
        }
    }
}
            
#endif
                        
                        
