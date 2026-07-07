/*
 * 2026 Hvate
 * All rights reserved.
 *
 * delay_test_t — 端到端延迟探针：在行情 tick 上按间隔下 IOC 单，统计下单到 ACCEPT/REJECT 的往返时延。
 *
 * 消息流：SUB_SYM → ACK_MKT → PUB_MKT（可选 sleep delay_）→ PLC_ORD → ORD_STS。
 * 配置由调用方传入 symbol、delay(ms)、interval(tick 间隔)、total_ticks、up_down_tick（方向与偏离 last 的 tick 数）。
 * 用于压测 Ts/Td 链路与网络抖动，非生产策略。
 */
#ifndef __PLOUTUS_PRICER_STRATEGY_DELAY_TEST_T__
#define __PLOUTUS_PRICER_STRATEGY_DELAY_TEST_T__

#include "strategy_stat_t.h"
#include "protobuf/order_t.pb.h"
#include "ploutus/protobuf/msg_t.h"
#include "ploutus/signal/signal_t.h"
#include "protobuf/market_data_t.pb.h"
#include "ploutus/interface/sender_i.h"
#include "ploutus/interface/receptor_i.h"

#include <vector>

namespace ploutus
{
    namespace pricer
    {
        namespace strategy
        {
            /**
            * 订阅单合约行情，每隔 interval_ 个 tick 在 last±up_down_tick 处发 IOC，结束时输出延迟统计。
            *
            * 生命周期：
            *   1. new_delay_tester → subscribe_symbol
            *   2. recv(PUB_MKT)：可选 sleep(delay_) → 每 interval_ tick place_order
            *   3. recv(ORD_STS ACCEPT/REJECT)：记录往返时延
            *   4. total_ticks_ 耗尽 → stop_test 输出均值/标准差
            */
            class delay_test_t : public ploutus::i::receptor_i, public std::enable_shared_from_this<delay_test_t>
            {
                private:
                    /**
                     * @param delay         收到 PUB_MKT 后模拟策略处理延迟（毫秒），0 表示不 sleep
                     * @param interval      每隔多少个 tick 发一单
                     * @param total_ticks   剩余可发单 tick 次数，减至 0 结束测试
                     * @param up_down_tick  相对 last 偏离 tick 数；正→卖 IOC，负→买 IOC
                    */
                    delay_test_t(
                        std::shared_ptr<i::sender_i> trade_server, 
                        std::shared_ptr<i::sender_i> signal_server, 
                        const std::string& symbol, int delay, int interval, int total_ticks, int up_down_tick);

                public:
                    /** 工厂：构造后需调用 subscribe_symbol 启动。 */
                    static std::shared_ptr<delay_test_t> new_delay_tester(
                        std::shared_ptr<ploutus::i::sender_i> trade_server, 
                        std::shared_ptr<ploutus::i::sender_i> signal_server, 
                        const std::string& symbol, int delay, int interval, int total_ticks, int up_down_tick);

                    ~delay_test_t(void);
                    delay_test_t(const delay_test_t&) = delete;
                    delay_test_t& operator = (const delay_test_t&) = delete;

                    /** 向 Ss 发 SUB_SYM，本实例作为 receptor 收 ACK_MKT/PUB_MKT。 */
                    void subscribe_symbol(const std::string& symbol);

                    /**
                     * 消息入口：ACK_MKT 打日志；PUB_MKT 驱动发单节奏；ORD_STS 记录时延。
                     * PUB_MKT 路径：delay_ sleep → count_++ → 每 interval_ tick 调用 place_order。
                    */
                    virtual void recv(const ploutus::protobuf::msg_t& msg) override final;

                private:
                    /** total_ticks_ 归零后：退订行情并统计 place/response 时间差（均值、标准差、极值）。 */
                    void stop_test();
                    /** 发 UNS_SYM 结束行情订阅。 */
                    void unsubscribe_symbol();
                    /**
                     * 构造 IOC 限价单发 Ts；timestamp 取本地纳秒，记入 place_order_times_。
                     * @param price last ± up_down_tick_ * ticksize_
                    */
                    void place_order(double price);
                    /** ACCEPT/REJECT 时将本地纳秒写入 order_response_times_，供 stop_test 算延迟。 */
                    void order_update(const ploutus::protobuf::order_result_t order_result);

                private:
                    int count_;                                           // 已收 PUB_MKT tick 计数；每 interval_ tick 发一单
                    int delay_;                                           // 收到 PUB_MKT 后模拟处理延迟（毫秒）；0 不 sleep
                    int interval_;                                        // 发单间隔（tick 数）
                    double ticksize_;                                     // 合约最小变动价位；定价 last±up_down_tick*ticksize
                    int total_ticks_;                                     // 剩余可发单次数；减至 0 触发 stop_test
                    int up_down_tick_;                                    // 相对 last 偏离 tick 数；正卖负买
                    std::string contract_;                                // SUB_SYM 订阅的 trade_symbol
                    std::vector<uint64_t> place_order_times_;             // 每次 place_order 的本地纳秒时间戳
                    std::vector<uint64_t> order_response_times_;          // ACCEPT/REJECT 的本地纳秒；与上配对算往返延迟
                    std::weak_ptr<ploutus::i::sender_i> signal_server_;   // SUB_SYM/UNS_SYM；避免与 Ss 循环引用
                    std::shared_ptr<ploutus::i::sender_i> trade_server_;  // 发 PLC_ORD；通常为 trade_server_t
            };
        }
    }
}
            
#endif
                        
                        
