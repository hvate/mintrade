/*
 * Copyrights (c) 2016 Zhenyu Wu
 * All rights reserved.
 */
#ifndef __PLOUTUS_EXCHANGE_MD_REPLAYER_T__
#define __PLOUTUS_EXCHANGE_MD_REPLAYER_T__

#include "src/ploutus/os/fstream.h"
#include "src/ploutus/i/sender_i.h"
#include "src/ploutus/protobuf/msg_t.h"
#include "src/ploutus/exchange/md_monitor_t.h"
#include "src/ploutus/protobuf/market_data_t.pb.h"
#include "src/ploutus/protobuf/subscription_t.pb.h"

#include <boost/filesystem/path.hpp>
#include <queue>
#include <vector>
#include <memory>
#include <utility>

namespace ploutus
{
    namespace exchange
    {

        class md_replayer_t : public i::sender_i, private md_monitor_t
        {
            public:
                md_replayer_t(const std::vector<boost::filesystem::path> & files);
                ~md_replayer_t();

            public:
                size_t run(size_t steps = 0);
                virtual void send(protobuf::msg_t& msg, std::shared_ptr<i::receptor_i> recptor) override final;

            private:
                void nxt_ifs();
                void process_subs();
                size_t process_marketdata(size_t steps);
                std::shared_ptr<os::ifstream> cur_ifs();

            private:
                size_t file_index_;
                std::shared_ptr<os::ifstream> ifs_;
                std::vector<boost::filesystem::path> files_;
                std::queue<std::shared_ptr<i::receptor_i>> unsubs_;
                std::queue<std::pair<protobuf::subscription_t, std::shared_ptr<i::receptor_i>>> subs_;
        };
    }
}
#endif
