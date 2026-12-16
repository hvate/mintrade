/*
 * 2026 Hvate
 * All rights reserved.
 *
 * market_data_request_t — FIX MarketDataRequest（MsgType=V）的字段读写：订阅或退订行情。
 */
#ifndef __PLOUTUS_FIX_MARKET_DATA_MARKET_DATA_REQUEST_T__
#define __PLOUTUS_FIX_MARKET_DATA_MARKET_DATA_REQUEST_T__

#include "fix/component/instrmt_md_req_grp_t.h"
#include "fix/component/md_req_grp_t.h"
#include "fix/message_i.h"
#include "fix/types/fix_types.h"

namespace ploutus
{
    namespace fix
    {
        namespace market_data
        {
            class market_data_request_t : public message_i
            {
                public:
                    types::msg_type_t msg_type() const override
                    {
                        return types::msg_type_t::MARKET_DATA_REQUEST;
                    }

                    types::subscription_request_type_t& subscription_request_type()
                    {
                        return subscription_request_type_;
                    }

                    const types::subscription_request_type_t& subscription_request_type() const
                    {
                        return subscription_request_type_;
                    }

                    component::instrmt_md_req_grp_t& instrmt_md_req_grp()
                    {
                        return instrmt_md_req_grp_;
                    }

                    const component::instrmt_md_req_grp_t& instrmt_md_req_grp() const
                    {
                        return instrmt_md_req_grp_;
                    }

                    component::md_req_grp_t& md_req_grp()
                    {
                        return md_req_grp_;
                    }

                    const component::md_req_grp_t& md_req_grp() const
                    {
                        return md_req_grp_;
                    }

                private:
                    types::subscription_request_type_t subscription_request_type_ =
                    types::subscription_request_type_t::SUBSCRIBE;
                    component::instrmt_md_req_grp_t instrmt_md_req_grp_;
                    component::md_req_grp_t md_req_grp_;
            };
        }
    }
}

#endif
