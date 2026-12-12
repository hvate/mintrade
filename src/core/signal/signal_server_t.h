/*
 * 2026 Hvate
 * All rights reserved.
 *
 * signal_server_t — 因子计算与订阅中枢（Ss）。
 *
 * 角色：
 *   - 实现 sender_i，接收 SUB_SIG / SUB_SYM / UNS_* 等
 *   - SUB_SYM：代策略向 Md 订阅，并将 PUB_MKT 转发给策略 receptor
 *   - SUB_SIG：按合约维护 calc_t → map_reducer_t → merger_t，PUB_SIG 推送给订阅者
 *   - 本地订阅（is_local）在进程内批处理，不经 ZMQ
 *
 * 依赖 Md sender（md_）；详见 docs/SIGNAL_SERVER.md、docs/SENDER_RECEPTOR.md。
 */
#ifndef __PLOUTUS_SIGNAL_SIGNAL_SERVER_T__
#define __PLOUTUS_SIGNAL_SIGNAL_SERVER_T__

#include "calc_t.h"
#include "merger_t.h"
#include "pinger_t.h"
#include "map_reducer_t.h"
#include "ploutus/protobuf/msg_t.h"
#include "ploutus/interface/sender_i.h"
#include "ploutus/interface/lifecycle_i.h"
#include "protobuf/subscription_t.pb.h"

#include <map>
#include <mutex>
#include <memory>

namespace ploutus
{
    namespace signal
    {
        /**
        * Signal Server：策略与 Md 之间的因子层，统一管理 calc/merger/pinger 生命周期。
        * new_signal_server(md, multi_thread) 为回测/实盘共用入口。
        */
        class signal_server_t : public ploutus::i::sender_i, public ploutus::i::lifecycle_i
        {
            public:
                ~signal_server_t(void);
                signal_server_t(const signal_server_t&) = delete;
                signal_server_t& operator = (const signal_server_t&) = delete;
                /** 处理 SUB_SIG/SUB_SYM/UNS_* 等；维护 receptor → calc/merger 映射。 */
                virtual void send(protobuf::msg_t& msg, std::shared_ptr<ploutus::i::receptor_i> receptor) final;
                /**
                 * 各合约的因子分发节点（SUB_SIG 建的 map_reducer）不再分发行情、因子不再更新，多线程分发的线程池 join；
                 * 之后的订阅请求忽略。幂等。SUB_SYM 的行情订阅直接挂在 Md 上（local 时经 md_cacher），
                 * 不经过这里，由 Md 关停来停（engine 里 Md 先于 Ss 停）。
                 */
                void shutdown() override;

            public:
                static std::shared_ptr<signal_server_t> new_signal_server(std::shared_ptr<ploutus::i::sender_i> md, bool multi_thread = false);

            private:
                signal_server_t(std::shared_ptr<ploutus::i::sender_i> md, bool multi_thread);

                /** 校验 SUB_SIG 字段（contract/signal name）；失败则不建 calc。 */
                bool check_signal_subscription(const protobuf::subscription_signal_t& sub_sig, std::shared_ptr<i::receptor_i> receptor);

                /** 按 contract 懒创建 map_reducer_t。 */
                std::shared_ptr<map_reducer_t> get_map_reducer(const std::string& contract);

                /** 按因子名懒创建 calc_t 并挂到 map_reducer。 */
                std::shared_ptr<calc_t> get_calc(const protobuf::subscription_signal_t& sub_sig);

                /** 每 receptor 一个 merger_t（本地/远程共用逻辑）。 */
                std::shared_ptr<merger_t> get_merger(const std::shared_ptr<i::receptor_i>& receptor);

                /** 与 merger 配对的 pinger，批结束刷新 cacher。 */
                std::shared_ptr<pinger_t> get_pinger(const std::shared_ptr<i::receptor_i>& receptor);

                /** local=true 返回 pinger，false 返回 merger。 */
                std::shared_ptr<batcher_i> get_batcher(bool local, const std::shared_ptr<i::receptor_i>& receptor);

                /** UNS 时拆除 receptor 的 batcher/merger/ping 链。 */
                void del_batcher(const std::shared_ptr<i::receptor_i>& receptor);

                /** 包装 calc：local 时 cacher+merger+pinger，远程仅 merger。 */
                std::shared_ptr<i::receptor_i> get_wrapper(bool local, const std::shared_ptr<i::receptor_i>& receptor);

                /** 策略 SUB_SYM 路径的 md_cacher 包装。 */
                std::shared_ptr<i::receptor_i> get_mcacher(const std::shared_ptr<i::receptor_i>& receptor);

                /** 移除 wrapper 链，返回被删的 calc receptor 集合。 */
                std::set<std::shared_ptr<i::receptor_i>> del_wrappers(const std::shared_ptr<i::receptor_i>& receptor);

                /** 移除 md_cacher 包装。 */
                std::set<std::shared_ptr<i::receptor_i>> del_mcachers(const std::shared_ptr<i::receptor_i>& receptor);

                /** calc 无订阅者时从 signal2calc_ 删除。 */
                std::set<std::shared_ptr<i::receptor_i>> del_calcs(const std::set<std::shared_ptr<i::receptor_i>>& deleted_receptors);

                /** map_reducer 空时从 contract2mapreducer_ 删除并 UNS_SYM。 */
                void del_map_reducers(const std::set<std::shared_ptr<i::receptor_i>>& calcs);

            private:
                std::mutex mutex_;
                bool shut_down_ = false;                                                                                           // 见 shutdown()；持 mutex_ 读写
                bool multi_thread_;                                                                                                // 传给 map_reducer；true 时 PUB_MKT fan-out 走线程池
                std::shared_ptr<ploutus::i::sender_i> md_;                                                                         // 上游 Md sender；代策略 SUB_SYM/UNS_SYM
                std::map<std::string, std::shared_ptr<calc_t>> signal2calc_;                                                       // 因子名 → calc_t；SUB_SIG 懒创建
                std::map<std::string, std::shared_ptr<map_reducer_t>> contract2mapreducer_;                                        // 合约 → 行情分发节点
                std::map<std::weak_ptr<i::receptor_i>, std::shared_ptr<merger_t>, std::owner_less<void>> recp2merger_;             // 策略 → 批合并器
                std::map<std::weak_ptr<i::receptor_i>, std::shared_ptr<pinger_t>, std::owner_less<void>> recp2pinger_;             // 策略 → 批结束 ping
                std::multimap<std::weak_ptr<i::receptor_i>, std::shared_ptr<i::receptor_i>, std::owner_less<void>> recp2wrapper_;  // 策略 → cacher/merger 链
                std::multimap<std::weak_ptr<i::receptor_i>, std::shared_ptr<i::receptor_i>, std::owner_less<void>> recp2mcacher_;  // 策略 → md_cacher 包装
        };
    }
}
#endif
