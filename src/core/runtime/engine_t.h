/*
 * 2026 Hvate
 * All rights reserved.
 *
 * engine_t — 运行时组装与关停：登记 Md / Ss / Ts / Td / 策略，shutdown() 按依赖顺序停掉它们的后台线程。
 *
 * 为什么要显式关停：Ts 队列里的下单任务捕获策略的 receptor，receptor 又持有 Ts 句柄，
 * 所以句柄的最后一个引用可能在 Ts 自己的工作线程上释放，那时只能分离线程。main 返回后
 * 它还在跑，碰到正在析构的静态配置就段错误。engine 在调用方线程上按顺序停掉并 join，
 * 不依赖引用计数何时归零。
 *
 * 关停顺序（同一角色内按登记的反序）：
 *   1. strategy：不再响应行情和因子、不再发单，等自己的后台任务（FAST 延迟单）结束；不撤单、不平仓
 *   2. md      ：停止推送行情
 *   3. signal  ：Ss 不再分发行情，停线程池
 *   4. trade   ：Ts 执行完已入队的命令后 join 工作线程
 *   5. td      ：断开柜台
 * 撤单平仓是业务决定，由调用方在 shutdown 之前做（regression_t::stop / kill，之后 Ts::wait_idle）。
 *
 * 用法：
 *   runtime::engine_t engine;
 *   auto md = engine.add(engine_t::role_t::md, std::make_shared<md_replayer_t>(files));
 *   auto ts = engine.add(engine_t::role_t::trade, trade_server_t::new_trade_server(td));
 *   ...
 *   engine.shutdown();   // 或让 engine 析构；须早于 main 返回
 */
#ifndef __PLOUTUS_RUNTIME_ENGINE_T__
#define __PLOUTUS_RUNTIME_ENGINE_T__

#include "ploutus/interface/lifecycle_i.h"

#include <memory>
#include <mutex>
#include <string>
#include <type_traits>
#include <vector>

namespace ploutus
{
    namespace runtime
    {
        class engine_t final
        {
            public:
                /* 声明顺序即关停顺序 */
                enum class role_t { strategy, md, signal, trade, td };

                engine_t() = default;
                /* 没调用过 shutdown 时在这里调用 */
                ~engine_t();

                engine_t(const engine_t&) = delete;
                engine_t& operator = (const engine_t&) = delete;

                /*
                 * 登记组件并原样返回。实现 i::lifecycle_i 的组件在 shutdown 时被停掉，其余只持有引用、关停后释放。
                 * 同一对象登记两次会被停两次（shutdown 幂等，无害）。shutdown 开始后再登记抛 std::logic_error。
                 */
                template <typename T>
                std::shared_ptr<T> add(role_t role, std::shared_ptr<T> component, const std::string& name = std::string())
                {
                    i::lifecycle_i* lifecycle = nullptr;
                    if constexpr (std::is_polymorphic<T>::value)
                    {
                        lifecycle = dynamic_cast<i::lifecycle_i*>(component.get());
                    }
                    add_component(role, name, component, lifecycle);
                    return component;
                }

                /*
                 * 按上面的顺序停掉全部组件，再按登记的反序释放引用。
                 * 只有第一次调用干活，之后（包括并发的第二次）立即返回。
                 * 某个组件 shutdown 抛异常时记 ERROR，继续停其余组件。
                 * 不得在被登记组件自己的线程上调用（如策略回调里）。
                 */
                void shutdown();

                /* 第一次 shutdown 已经执行完 */
                bool is_shut_down() const;
                /* 当前登记的组件数（shutdown 后为 0） */
                std::size_t size() const;

                static const char* role_name(role_t role);

            private:
                struct entry_t
                {
                    role_t role;
                    std::string name;
                    std::shared_ptr<void> owner;
                    i::lifecycle_i* lifecycle;   // owner 存活期间有效；不实现 lifecycle_i 时为空
                };

                enum class state_t { running, shutting_down, shut_down };

                void add_component(role_t role, const std::string& name, std::shared_ptr<void> owner, i::lifecycle_i* lifecycle);

                mutable std::mutex mutex_;
                std::vector<entry_t> entries_;
                state_t state_ = state_t::running;
        };
    } // namespace runtime
} // namespace ploutus

#endif
