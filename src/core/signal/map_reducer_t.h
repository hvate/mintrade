/*
 * 2026 Hvate
 * All rights reserved.
 *
 * map_reducer_t — 合约级行情分发器：同一 contract 的 PUB_MKT 分发给多个 calc/batcher 订阅者。
 *
 * multi_thread=true 时用线程池并行 process；管理 ACK_MKT 状态与 add/del receptor 生命周期。
 */
#ifndef __PLOUTUS_SIGNAL_MAP_REDUCER_T__
#define __PLOUTUS_SIGNAL_MAP_REDUCER_T__

#include "batcher_i.h"
#include "ploutus/interface/sender_i.h"
#include "ploutus/interface/receptor_i.h"

#include <set>
#include <memory>

namespace ploutus
{
    namespace signal
    {
        /**
        * 合约级行情 Map-Reduce 节点：同一 contract 的 PUB_MKT 分发给多个 calc/batcher。
        * 首次 add 时向 md 代发 SUB_SYM；empty 时上层 UNS_SYM。
        */
        class map_reducer_t final : public i::receptor_i
        {
            private:
                /** @param multithread true 时 PUB_MKT fan-out 走线程池。 */
                map_reducer_t(const std::string& contract, bool multi_thread);

            public:
                /**
                 * 工厂：每 contract 单例 map_reducer；multi_thread 控制 PUB_MKT 并行 fan-out。
                 * @param md 上游 Md sender，用于代发 SUB_SYM
                */
                static std::shared_ptr<map_reducer_t> new_map_reducer(const std::string& contract, const std::shared_ptr<i::sender_i>& md, bool multi_thread = false);
                ~map_reducer_t(void);
                map_reducer_t(const map_reducer_t&) = delete;
                map_reducer_t& operator = (const map_reducer_t&) = delete;

                /** 无 calc 订阅者为 true。 */
                bool empty();

                /** 不再分发行情、不再接新订阅；多线程分发时 join 线程池。幂等。 */
                void shutdown();

                /** 移除 calc/batcher 对；可能触发 UNS_SYM。 */
                void del(const std::set<std::shared_ptr<receptor_i>>& rcvs);

                /**
                 * SUB_SYM 结果 ACK_MKT 与 PUB_MKT 入口；
                 * 将行情 map 到各 calc_t（经 batcher 包装）。
                */
                virtual void recv(const protobuf::msg_t& msg) override final;

                /**
                 * 注册 calc receptor 与 batcher；首次 add 时向 md 发 SUB_SYM。
                 * @param batcher merger 或 pinger，控制批模式
                */
                void add(const std::shared_ptr<receptor_i>& rcv, const std::shared_ptr<batcher_i>& batcher);

            private:
                class inline_dispatcher_t;
                class parallel_dispatcher_t;
                std::unique_ptr<inline_dispatcher_t> dispatcher_;
        };
    }
}

#endif
