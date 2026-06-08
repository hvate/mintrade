/*
 * 2026 Hvate
 * All rights reserved.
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
		class sender_i
		{
		public:
			virtual void send(protobuf::msg_t& req, std::shared_ptr<receptor_i> receptor) = 0;
			virtual ~sender_i() {}
		};
	}
}

#endif
