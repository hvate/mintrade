/*
 * 2026 Hvate
 * All rights reserved.
 *
 * sender_i — 全链路异步请求发送抽象。
 *
 * 调用约定：send(req, receptor) 发出 msg_t 请求；对端处理完成后通过 receptor->recv(resp) 回调。
 * 实现方包括 Md/Td 适配器、Signal Server、Trade Server、MdReplayer、Bridge 等。
 * 详见 docs/SENDER_RECEPTOR.md。
 */

#ifndef __PLOUTUS_I_SENDER_I__
#define __PLOUTUS_I_SENDER_I__

#include "receptor_i.h"
#include <ploutus/protobuf/msg_t.h>

#include <memory>

namespace ploutus
{
    	namespace i
    	{
        		/**
        		 * 异步请求发送方：构造 msg_t 后调用 send，对端处理完毕回调 receptor->recv(resp)。
        		 * 实现方：Md/Td 适配器、Signal Server、Trade Server、MdReplayer、Bridge 等。
        		 */
        		class sender_i
        		{
            		public:
            			/** 发送请求；receptor 用于接收该请求对应的下行响应（ACK、PUB、ORD_STS 等）。 */
            			virtual void send(protobuf::msg_t& req, std::shared_ptr<receptor_i> receptor) = 0;
            			virtual ~sender_i() {}
        		};
    	}
}

#endif
