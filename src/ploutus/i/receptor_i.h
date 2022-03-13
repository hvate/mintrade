/*
 * Copyrights (c) 2014 Zhenyu Wu
 * All rights reserved.
 */

#ifndef __PLOUTUS_I_RECEPTOR_I__
#define __PLOUTUS_I_RECEPTOR_I__

#include "../protobuf/msg_t.h"
#include <memory>
#include <mutex>
#include <cassert>

namespace ploutus
{
	namespace i
	{
		class receptor_i
		{
		public:
			virtual void recv(const protobuf::msg_t & resp) = 0;
			virtual ~receptor_i() {}
		};

        class receptor_chain_i: public receptor_i
        {
            public:
                receptor_chain_i() = default;
                receptor_chain_i(const std::shared_ptr<receptor_i> & chain)
                    : chain_(chain)
                {
                }

                void set_chain(const std::shared_ptr<receptor_i> & chain)
                {
                    std::unique_lock<std::mutex> lock(mutex_);
                    chain_ = chain;
                }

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

        class receptor_wchain_i: public receptor_i
        {
            public:
                receptor_wchain_i() = default;
                receptor_wchain_i(const std::shared_ptr<receptor_i> & chain)
                    : chain_(chain)
                {
                }

                void set_chain(const std::shared_ptr<receptor_i> & chain)
                {
                    std::unique_lock<std::mutex> lock(mutex_);
                    chain_ = chain;
                }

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
