/*
 * 2026 Hvate
 * All rights reserved.
 *
 * lifecycle_i — 有后台线程或异步任务的组件实现它，由 runtime::engine_t 按依赖顺序显式关停。
 * 关停不靠析构：析构可能发生在组件自己的线程上（最后一个引用在任务里释放），那时 join 不了，
 * 进程退出时线程还在跑就会碰到正在析构的静态对象。
 */
#ifndef __PLOUTUS_I_LIFECYCLE_I__
#define __PLOUTUS_I_LIFECYCLE_I__

namespace ploutus
{
    namespace i
    {
        class lifecycle_i
        {
            public:
                virtual ~lifecycle_i() = default;

                /*
                 * 停掉本组件的后台线程和在途异步任务，返回后它们都已结束（在调用方线程上 join）。
                 * 之后本组件不再主动发起回调；再发给它的请求被忽略或拒绝（各实现注明）。
                 * 幂等；不得在本组件自己的线程上调用（如在它的回调里）。
                 */
                virtual void shutdown() = 0;
        };
    } // namespace i
} // namespace ploutus

#endif
