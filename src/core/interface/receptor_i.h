/*
 * 2026 Hvate
 * All rights reserved.
 *
 * receptor_i — 下行消息回调抽象；与 sender_i 配对构成 ploutus 全链路 IO 模型。
 *
 * receptor_chain_i  ：强引用链，适合长期持有的下游（如 order_handler → regression）。
 * receptor_wchain_i ：weak_ptr 链，避免 sender/receptor 循环引用（如 Trade Server 侧策略注册）。
 */

#ifndef __PLOUTUS_I_RECEPTOR_I__
#define __PLOUTUS_I_RECEPTOR_I__

#include "ploutus/protobuf/msg_t.h"

#include <mutex>
#include <memory>
#include <cassert>

namespace ploutus
{
    namespace i
    {
        	/** 下行消息回调：与 sender_i 配对，recv 处理推送或应答。 */
        	class receptor_i
        	{
            	public:
            		/** 处理下行 msg_t（PUB_MKT / PUB_SIG / ORD_STS 等）；type 决定 buf 指向的 protobuf 类型。 */
            		virtual void recv(const protobuf::msg_t& resp) = 0;
            		virtual ~receptor_i() {}
        	};

            /**
            * 强引用责任链：chain_ 持有 shared_ptr，适合长期固定的下游（如 order_handler → regression）。
            * chain_recv 在本地处理完后转发至 set_chain 注册的下一环。
            */
            class receptor_chain_i : public receptor_i
            {
                public:
                    receptor_chain_i() = default;
                    receptor_chain_i(const std::shared_ptr<receptor_i>& chain)
                      : chain_(chain)
                    {
                    }

                    /** 线程安全地替换下游 receptor。 */
                    void set_chain(const std::shared_ptr<receptor_i>& chain)
                    {
                        std::unique_lock<std::mutex> lock(mutex_);
                        chain_ = chain;
                    }

                    /** 若下游仍存活则转发 recv。 */
                    void chain_recv(const protobuf::msg_t & resp)
                    {
                        if (auto chain = get_chain())
                        {
                            chain->recv(resp);
                        }
                    }

                private:
                    std::shared_ptr<receptor_i> get_chain()
                    {
                        std::unique_lock<std::mutex> lock(mutex_);
                        auto chain = chain_;
                        return chain;
                    }

                private:
                    std::mutex mutex_;
                    std::shared_ptr<receptor_i> chain_;
            };

            /**
            * 弱引用责任链：chain_ 为 weak_ptr，避免 Ts/策略双向 shared_ptr 循环引用。
            * 典型：trade_server_t 注册策略、order_handler 挂 losswin/regression 下游。
            */
            class receptor_wchain_i : public receptor_i
            {
                public:
                    receptor_wchain_i() = default;
                    receptor_wchain_i(const std::shared_ptr<receptor_i>& chain)
                      : chain_(chain)
                    {
                    }

                    void set_chain(const std::shared_ptr<receptor_i>& chain)
                    {
                        std::unique_lock<std::mutex> lock(mutex_);
                        chain_ = chain;
                    }

                    /** lock 成功才转发；下游已析构则静默丢弃。 */
                    void chain_recv(const protobuf::msg_t& resp)
                    {
                        if (auto chain = get_chain())
                        {
                            chain->recv(resp);
                        }
                    }

                private:
                    std::shared_ptr<receptor_i> get_chain()
                    {
                        std::unique_lock<std::mutex> lock(mutex_);
                        auto chain = chain_.lock();
                        return chain;
                    }

                private:
                    std::mutex mutex_;
                    std::weak_ptr<receptor_i> chain_;
            };
    }
}

#endif
