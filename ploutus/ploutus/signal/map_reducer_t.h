/* 2016 Zhenyu Wu
 * All rights reserved.
 */
#ifndef __PLOUTUS_SIGNAL_MAP_REDUCER_T__
#define __PLOUTUS_SIGNAL_MAP_REDUCER_T__

#include "batcher_i.h"
#include "../i/receptor_i.h"
#include "../i/sender_i.h"

#include <memory>
#include <set>

namespace ploutus
{
    namespace signal
    {
        class map_reducer_t final:
            public i::receptor_i
        {
            private:
                map_reducer_t(
                        const std::string & contract,
                        bool multithread);
            public:
                static std::shared_ptr<map_reducer_t> new_map_reducer(
                    const std::string & contract,
                    const std::shared_ptr<i::sender_i> & md,
                    bool multithread = true);
                ~map_reducer_t(void);
                map_reducer_t(const map_reducer_t &) = delete;
                map_reducer_t & operator = (const map_reducer_t &) = delete;

                void add(
                        const std::shared_ptr<receptor_i> & rcv,
                        const std::shared_ptr<batcher_i> & batcher);
                void del(const std::set<std::shared_ptr<receptor_i>> & rcvs);
                bool empty();
                virtual void recv(const protobuf::msg_t & msg) override final;
            private:
                class impl_t;
                class mimpl_t;
                std::unique_ptr<impl_t> impl_;
        };
    }
}

#endif
