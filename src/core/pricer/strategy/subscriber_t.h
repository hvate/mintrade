/*
 * 2026 Hvate
 * All rights reserved.
 *
 * subscriber_t — 策略向 Ss 订阅、退订的辅助基类（SUB_SYM / SUB_SIG / UNS_*）。
 *
 * regression_t 公有继承；signal_server_ 为 weak_ptr，避免与 Ss 循环引用。
 */
#ifndef __PLOUTUS_PRICER_STRATEGY_SUBSCRIBER_T__
#define __PLOUTUS_PRICER_STRATEGY_SUBSCRIBER_T__

#include "ploutus/interface/sender_i.h"
#include "ploutus/interface/receptor_i.h"

#include <memory>

namespace ploutus
{
    namespace pricer
    {
        namespace strategy
        {
            /*
             * 封装向 Ss 发订阅 / 退订 msg_t 的重复代码。
             *
             * regression_t 公有继承；stop/kill 时通过 unsubscribe_all 一次性退订。
             */
            class subscriber_t
            {
                public:
                    /*
                     * @param signal_server 通常为 signal_server_t 的 shared_ptr，内部存 weak_ptr。
                     */
                    explicit subscriber_t(std::shared_ptr<ploutus::i::sender_i> signal_server);
                    ~subscriber_t();
                    subscriber_t(const subscriber_t&) = delete;

                    /* 依次 UNS_SYM、UNS_SIG，策略停止时调用。 */
                    void unsubscribe_all(std::shared_ptr<ploutus::i::receptor_i> receptor);

                    /* 发 UNS_SYM；receptor 为收 PUB_MKT 的策略实例。 */
                    void unsubscribe_symbol(std::shared_ptr<ploutus::i::receptor_i> receptor);

                    /* 发 UNS_SIG；退订该 receptor 的全部因子订阅。 */
                    void unsubscribe_signal(std::shared_ptr<ploutus::i::receptor_i> receptor);

                    /*
                     * 发 SUB_SYM；Ss 代向 Md 订阅并将 PUB_MKT 转发给 receptor。
                     * @param symbol symbol_list.conf 中的合约名
                     */
                    void subscribe_symbol(const std::string& symbol, std::shared_ptr<ploutus::i::receptor_i> receptor);

                    /*
                     * 发 SUB_SIG；按 symbol 订阅 signals.conf 中配置的因子流。
                     * @param symbol 因子所属合约（port 或 trade_symbol）
                     */
                    void subscribe_signal(const std::string& symbol, std::shared_ptr<ploutus::i::receptor_i> receptor);

                private:
                    std::weak_ptr<ploutus::i::sender_i> signal_server_;  // 通常为 Ss；weak 避免与策略循环引用
            };
        }
    }
}

#endif
