/*
 * Copyrights (c) 2016 Zhenyu Wu
 * All rights reserved.
 */
#ifndef __PLOUTUS_EXCHANGE_MD_REPLAYER_T__
#define __PLOUTUS_EXCHANGE_MD_REPLAYER_T__

#include "../../i/sender_i.h"
#include "../../exchange/md_monitor_t.h"
#include "../../protobuf/msg_t.h"
#include "../os/fstream.h"
#include "protobuf/market_data_t.pb.h"
#include "protobuf/subscription_t.pb.h"

#include <boost/filesystem/path.hpp>
#include <vector>
#include <memory>
#include <queue>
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

                virtual void send(
                        protobuf::msg_t & msg,
                        std::shared_ptr<i::receptor_i> recptor) override final;

                size_t run(size_t steps = 0);
            private:
                std::shared_ptr<os::ifstream> cur_ifs();
                void nxt_ifs();
                void process_subs();
                size_t process_marketdata(size_t steps);
            private:
                std::queue<std::pair<protobuf::subscription_t, std::shared_ptr<i::receptor_i>>> subs_;
                std::queue<std::shared_ptr<i::receptor_i>> unsubs_;
                std::vector<boost::filesystem::path> files_;
                size_t file_index_;
                std::shared_ptr<os::ifstream> ifs_;
        };
    }
}
#endif
