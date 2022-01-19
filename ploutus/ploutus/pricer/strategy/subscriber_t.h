/* 
 * Copyright 2017 YanYun Tech Co., Ltd.    
 * All rights reserved.
 * @author, Ping Xu   
 */
#ifndef __PLOUTUS_PRICER_STRATEGY_SUBSCRIBER_T__
#define __PLOUTUS_PRICER_STRATEGY_SUBSCRIBER_T__

#include "../../i/sender_i.h"
#include "../../i/receptor_i.h"

#include <memory>

namespace ploutus
{
    namespace pricer
    {
        namespace strategy
        {
            class subscriber_t
            {
            public:
                subscriber_t(
                    std::shared_ptr<ploutus::i::sender_i> signal_server);
                ~subscriber_t(void);
                subscriber_t(const subscriber_t &) = delete;

                void subscribe_symbol(
                    const std::string & symbol,
                    std::shared_ptr<ploutus::i::receptor_i> receptor);
                void subscribe_signal(
                    const std::string & symbol,
                    std::shared_ptr<ploutus::i::receptor_i> receptor);
                void unsubscribe_symbol(
                    std::shared_ptr<ploutus::i::receptor_i> receptor);
                void unsubscribe_signal(
                    std::shared_ptr<ploutus::i::receptor_i> receptor);
                void unsubscribe_all(
                    std::shared_ptr<ploutus::i::receptor_i> receptor);

            private:
                std::weak_ptr<ploutus::i::sender_i> signal_server_;
            };
                
        }
    }
}

#endif
