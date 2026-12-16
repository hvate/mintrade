/*
 * 2026 Hvate
 * All rights reserved.
 *
 * map_reducer_t — 合约级行情分发器：同一 contract 的 PUB_MKT 分发给多个 calc/batcher 订阅者。
 *
 * multi_thread=true 时用线程池并行 process；管理 ACK_MKT 状态与 add/del receptor 生命周期。
 *
 * 两把锁：
 *   - state 锁只护账本（订阅者表、ACK 状态），持锁期间不调任何外部对象；
 *   - dispatch 锁串行化一次次分发（PUB_MKT / ACK_MKT）与线程池增减，分发时先在 state 锁里拷一份订阅者，
 *     放掉 state 锁再回调。
 * add/del 只拿 state 锁，所以策略在自己的锁里退订、同时本合约正在分发并等这把策略锁时不会互等。
 * 代价：del 返回后，已经开始的那一次分发仍可能把这一条 tick 交给刚删掉的 calc/batcher。
 */
#ifndef __PLOUTUS_SIGNAL_MAP_REDUCER_T__
#define __PLOUTUS_SIGNAL_MAP_REDUCER_T__

#include "batcher_i.h"
#include "ack_state_t.h"
#include "ploutus/interface/sender_i.h"
#include "ploutus/interface/receptor_i.h"

#include <set>
#include <memory>

namespace ploutus
{
    namespace signal
    {
        /*
         * 合约级行情 Map-Reduce 节点：同一 contract 的 PUB_MKT 分发给多个 calc/batcher。
         * 建好后由调用方放掉自己的锁再 subscribe 向 md 发 SUB_MKT；empty 时上层发 UNS_MKT。
         */
        class map_reducer_t final : public i::receptor_i, public std::enable_shared_from_this<map_reducer_t>
        {
            private:
                /*
                 * @param multi_thread true 时 PUB_MKT fan-out 走线程池。
                 */
                map_reducer_t(const std::string& contract, bool multi_thread);

            public:
                /*
                 * 工厂：只建节点，不订阅行情；调用方放锁后调 subscribe。
                 * @param contract 合约
                 * @param multi_thread true 时 PUB_MKT fan-out 走线程池
                 */
                static std::shared_ptr<map_reducer_t> new_map_reducer(const std::string& contract, bool multi_thread = false);
                ~map_reducer_t(void);
                map_reducer_t(const map_reducer_t&) = delete;
                map_reducer_t& operator = (const map_reducer_t&) = delete;

                /* 合约名。 */
                const std::string& contract() const;

                /*
                 * 以本节点为接收方向 md 发 SUB_MKT。不能在持有会被回调路径用到的锁时调：md 可能当场回 ACK_MKT。
                 * @param md 上游 Md sender
                 */
                void subscribe(const std::shared_ptr<i::sender_i>& md);

                /* 无 calc 订阅者为 true。 */
                bool empty();

                /* md 已拒绝本合约的订阅（之后的 add 都会被拒）。 */
                bool erred();

                /* 不再分发行情、不再接新订阅；多线程分发时 join 线程池。幂等。 */
                void shutdown();

                /*
                 * 从账本里摘掉订阅者，只改账本、不回调。
                 * @param rcvs 要摘掉的 calc：与它配对的所有 batcher 一起摘
                 * @param batchers 要摘掉的 batcher（退订的策略的 merger/pinger）：别的策略还在用的 calc 留下，只摘这一对
                 */
                void del(const std::set<std::shared_ptr<receptor_i>>& rcvs, const std::set<std::shared_ptr<batcher_i>>& batchers);

                /*
                 * SUB_MKT 结果 ACK_MKT 与 PUB_MKT 入口；
                 * 将行情 map 到各 calc_t（经 batcher 包装）。
                 */
                virtual void recv(const protobuf::msg_t& msg) override final;

                /*
                 * 登记 calc receptor 与 batcher，只改账本、不回调。
                 * @param rcv 接收行情的 calc_t
                 * @param batcher merger 或 pinger，控制批模式
                 * @return 已知 md 结论时返回 kAccepted / kRejected，调用方放锁后把 ACK_MKT 交给 rcv；
                 *         kPending 表示 ACK_MKT 到了由本节点统一回；被拒时不登记
                 */
                ack_state_t add(const std::shared_ptr<receptor_i>& rcv, const std::shared_ptr<batcher_i>& batcher);

            private:
                class inline_dispatcher_t;
                class parallel_dispatcher_t;
                std::unique_ptr<inline_dispatcher_t> dispatcher_;
        };
    }
}

#endif
