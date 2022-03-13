/* 2016 Zhenyu Wu & Ping Xu
 * All rights reserved.
 */
#ifndef __PLOUTUS_SIGNAL_CALC_T__
#define __PLOUTUS_SIGNAL_CALC_T__

#include "src/ploutus/i/receptor_i.h"

#include <set>
#include <mutex>
#include <memory>
#include <string>

namespace ploutus
{
    namespace signal
    {
        class calc_t final: public ploutus::i::receptor_i
        {
            public:
                calc_t(const std::string & signal_name);
                ~calc_t(void);
                calc_t(const calc_t &) = delete;
                calc_t & operator = (const calc_t &) = delete;

            public:
                bool empty();
                void add(const std::shared_ptr<i::receptor_i> & receptor);
                virtual void recv(const protobuf::msg_t & msg) override final;
                void del(const std::set<std::shared_ptr<i::receptor_i>> & receptors);

            private:
                class imp_t;
                std::unique_ptr<imp_t> imp_;
        };
    }
}

#endif
