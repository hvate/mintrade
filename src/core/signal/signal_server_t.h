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
 *
 * 锁：mutex_ 只护账本（下面的各张表），持锁期间不调 md_、不回调策略；要回的 ACK、要发给 Md 的
 * SUB_MKT / UNS_MKT 先记下来，放锁后再做。策略在任何回调里再订阅、退订都不会撞上这把锁。
 */
#ifndef __PLOUTUS_SIGNAL_SIGNAL_SERVER_T__
#define __PLOUTUS_SIGNAL_SIGNAL_SERVER_T__

#include "calc_t.h"
#include "merger_t.h"
#include "pinger_t.h"
#include "map_reducer_t.h"
#include "ploutus/protobuf/msg_t.h"
#include "protobuf/subscription_t.pb.h"
#include "ploutus/interface/sender_i.h"
#include "ploutus/interface/lifecycle_i.h"

#include <map>
#include <set>
#include <mutex>
#include <memory>
#include <vector>
#include <functional>

namespace ploutus
{
    namespace signal
    {
        /*
         * Ss（因子服务）：策略与 Md 之间的因子层，统一管理 calc/merger/pinger 生命周期。
         * new_signal_server(md, multi_thread) 为回测/实盘共用入口。
         */
        class signal_server_t : public ploutus::i::sender_i, public ploutus::i::lifecycle_i
        {
            public:
                ~signal_server_t(void);
                signal_server_t(const signal_server_t&) = delete;
                signal_server_t& operator = (const signal_server_t&) = delete;
                /* 按 msg.type 分派 SUB_SYM / UNS_SYM / SUB_SIG / UNS_SIG；其余类型记警告。 */
                virtual void send(protobuf::msg_t& msg, std::shared_ptr<ploutus::i::receptor_i> receptor) final;
                /*
                 * 各合约的因子分发节点（SUB_SIG 建的 map_reducer）不再分发行情、因子不再更新，多线程分发的线程池 join；
                 * 之后的订阅请求忽略。幂等。SUB_SYM 的行情订阅直接挂在 Md 上（local 时经 md_cacher），
                 * 不经过这里，由 Md 关停来停（engine 里 Md 先于 Ss 停）。
                 */
                void shutdown() override;

            public:
                static std::shared_ptr<signal_server_t> new_signal_server(std::shared_ptr<ploutus::i::sender_i> md, bool multi_thread = false);

            private:
                /* 放锁后要做的回调（ACK、向 md 订阅 / 退订）；持锁时只往里记。 */
                typedef std::vector<std::function<void()>> deferred_t;

                signal_server_t(std::shared_ptr<ploutus::i::sender_i> md, bool multi_thread);

                /* 依次执行放锁后的回调；某个回调抛异常只记日志，其余照做。 */
                static void run_deferred(deferred_t& deferred);

                /* 关停后的请求只记一条日志。 */
                static void ignore_after_shutdown(const char* what);

                /* SUB_SYM：local 时经 md_cacher 包装，向 Md 订阅行情。 */
                void sub_sym(protobuf::subscription_t& sub_mkt, const std::shared_ptr<i::receptor_i>& receptor);

                /* UNS_SYM：退掉该策略的行情订阅（local 时退掉它的 md_cacher）。 */
                void uns_sym(protobuf::unsubscription_t& uns, const std::shared_ptr<i::receptor_i>& receptor);

                /* SUB_SIG：校验配置，登记 calc / map_reducer，放锁后回 ACK、向 Md 订阅新合约。 */
                void sub_sig(const protobuf::subscription_signal_t& sub_sig, const std::shared_ptr<i::receptor_i>& receptor);

                /* UNS_SIG：拆掉该策略的全部因子订阅，放锁后向 Md 退订空了的合约，回 AKU_SIG。 */
                void uns_sig(const std::shared_ptr<i::receptor_i>& receptor);

                /* 合约不认识时回拒绝的 ACK_MKT（local 时用原生 market_data_t）。 */
                static void reject_sym(const protobuf::subscription_t& sub_mkt, const std::shared_ptr<i::receptor_i>& receptor);

                /* 因子配置不对时回拒绝的 ACK_SIG（local 时用原生 signal_t）。 */
                static void reject_sig(const protobuf::subscription_signal_t& sub_sig, const std::shared_ptr<i::receptor_i>& receptor);

                /* 持 mutex_ 调：登记一条因子订阅，要回的 ACK 与要发的 SUB_MKT 记进 deferred。 */
                void add_signal(const protobuf::subscription_signal_t& sub_sig, const std::shared_ptr<i::receptor_i>& receptor, deferred_t& deferred);

                /* 持 mutex_ 调：按 contract 取 map_reducer；没有或被 md 拒过时新建，SUB_MKT 记进 deferred。 */
                std::shared_ptr<map_reducer_t> get_map_reducer(const std::string& contract, deferred_t& deferred);

                /* 持 mutex_ 调：按因子名取 calc_t；没有或行情订阅被拒过时新建（旧的从各 map_reducer 摘掉）。 */
                std::shared_ptr<calc_t> get_calc(const std::string& name, deferred_t& deferred);

                /* 每 receptor 一个 merger_t（非 local 订阅的批合并器）。 */
                std::shared_ptr<merger_t> get_merger(const std::shared_ptr<i::receptor_i>& receptor);

                /* 每 receptor 一个 pinger_t（local 订阅批结束提醒策略）。 */
                std::shared_ptr<pinger_t> get_pinger(const std::shared_ptr<i::receptor_i>& receptor);

                /* local=true 返回 pinger，false 返回 merger。 */
                std::shared_ptr<batcher_i> get_batcher(bool local, const std::shared_ptr<i::receptor_i>& receptor);

                /* UNS_SIG 时拆掉 receptor 的 merger / pinger，返回拆下的 batcher。 */
                std::set<std::shared_ptr<batcher_i>> del_batchers(const std::shared_ptr<i::receptor_i>& receptor);

                /* 包装 calc 的下游：local 时新建 cacher（配 pinger），非 local 用 merger。 */
                std::shared_ptr<i::receptor_i> get_wrapper(bool local, const std::shared_ptr<i::receptor_i>& receptor);

                /* 策略 SUB_SYM 路径的 md_cacher 包装。 */
                std::shared_ptr<i::receptor_i> get_mcacher(const std::shared_ptr<i::receptor_i>& receptor);

                /* 移除 wrapper 链，返回被删的 wrapper 集合。 */
                std::set<std::shared_ptr<i::receptor_i>> del_wrappers(const std::shared_ptr<i::receptor_i>& receptor);

                /* 移除 md_cacher 包装。 */
                std::set<std::shared_ptr<i::receptor_i>> del_mcachers(const std::shared_ptr<i::receptor_i>& receptor);

                /* calc 无订阅者时从 signal2calc_ 删除，返回删掉的 calc。 */
                std::set<std::shared_ptr<i::receptor_i>> del_calcs(const std::set<std::shared_ptr<i::receptor_i>>& deleted_receptors);

                /*
                 * 从各 map_reducer 摘掉 calc 与 batcher；空了的从 contract2mapreducer_ 删除，UNS_MKT 记进 deferred。
                 * @param calcs 已删掉的 calc
                 * @param batchers 退订策略的 merger / pinger（别的策略还在用的 calc 上也要摘掉这一对）
                 */
                void del_map_reducers(const std::set<std::shared_ptr<i::receptor_i>>& calcs, const std::set<std::shared_ptr<batcher_i>>& batchers, deferred_t& deferred);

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
