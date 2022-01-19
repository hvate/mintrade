/* 2016 Ping Xu
 * All rights reserved.
 */
#ifndef __PLOUTUS_SIGNAL_SIGNAL_SERVER_T__
#define __PLOUTUS_SIGNAL_SIGNAL_SERVER_T__

#include "../protobuf/msg_t.h"
#include "../i/sender_i.h"
#include "protobuf/subscription_t.pb.h"
#include "merger_t.h"
#include "pinger_t.h"
#include "calc_t.h"
#include "map_reducer_t.h"

#include <memory>
#include <map>
#include <mutex>

namespace ploutus
{
    namespace signal
    {
        class signal_server_t : public ploutus::i::sender_i
        {
            private:
                signal_server_t(
                        std::shared_ptr<ploutus::i::sender_i> md,
                        bool multthread);
            public:
                static std::shared_ptr<signal_server_t> new_signal_server(
                        std::shared_ptr<ploutus::i::sender_i> md,
                        bool multthread = true);
                ~signal_server_t(void);
                signal_server_t(const signal_server_t &) = delete;
                signal_server_t & operator = (const signal_server_t &) = delete;

                virtual void send(
                        protobuf::msg_t & msg,
                        std::shared_ptr<ploutus::i::receptor_i> receptor) final;

            private:
                bool check_signal_subscription(
                        const protobuf::subscription_signal_t & sub_sig,
                        std::shared_ptr<i::receptor_i> receptor);
                std::shared_ptr<map_reducer_t> get_map_reducer(
                        const std::string & contract);
                std::shared_ptr<calc_t> get_calc(
                        const protobuf::subscription_signal_t & sub_sig);
                std::shared_ptr<merger_t> get_merger(
                        const std::shared_ptr<i::receptor_i> & receptor);
                std::shared_ptr<pinger_t> get_pinger(
                        const std::shared_ptr<i::receptor_i> & receptor);
                std::shared_ptr<batcher_i> get_batcher(
                        bool local,
                        const std::shared_ptr<i::receptor_i> & receptor);
                void del_batcher(
                        const std::shared_ptr<i::receptor_i> & receptor);
                std::shared_ptr<i::receptor_i> get_wrapper(
                        bool local,
                        const std::shared_ptr<i::receptor_i> & receptor);
                std::shared_ptr<i::receptor_i> get_mcacher(
                        const std::shared_ptr<i::receptor_i> & receptor);
                std::set<std::shared_ptr<i::receptor_i>> del_wrappers(
                        const std::shared_ptr<i::receptor_i> & receptor);
                std::set<std::shared_ptr<i::receptor_i>> del_mcachers(
                        const std::shared_ptr<i::receptor_i> & receptor);
                std::set<std::shared_ptr<i::receptor_i>> del_calcs(
                        const std::set<std::shared_ptr<i::receptor_i>> & deleted_receptors);
                void del_map_reducers(
                        const std::set<std::shared_ptr<i::receptor_i>> & calcs);
            private:
                std::shared_ptr<ploutus::i::sender_i> md_;
                std::map<std::string, std::shared_ptr<calc_t>> signal2calc_;
                std::map<std::string, std::shared_ptr<map_reducer_t>> contract2mapreducer_;
                std::map<
                    std::shared_ptr<i::receptor_i>,
                    std::shared_ptr<merger_t>> recp2merger_;
                std::map<
                    std::shared_ptr<i::receptor_i>,
                    std::shared_ptr<pinger_t>> recp2pinger_;
                std::multimap<
                    std::shared_ptr<i::receptor_i>,
                    std::shared_ptr<i::receptor_i>> recp2wrapper_;
                std::multimap<
                    std::shared_ptr<i::receptor_i>,
                    std::shared_ptr<i::receptor_i>> recp2mcacher_;
                std::mutex mutex_;
                bool multthread_;
        };
    }
}

#endif
