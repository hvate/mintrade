/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 * @author Ping Xu
 */
#ifndef __PLOUTUS_PRICER_STRATEGY_SIGNAL_DUMPER_T__
#define __PLOUTUS_PRICER_STRATEGY_SIGNAL_DUMPER_T__

#include "subscriber_t.h"
#include "src/ploutus/i/sender_i.h"
#include "src/ploutus/protobuf/msg_t.h"
#include "src/ploutus/signal/signal_t.h"
#include "src/ploutus/time/clock_range_t.h"
#include "src/ploutus/protobuf/storage_t.h"
#include "src/ploutus/signal/market_data_t.h"

#include <boost/filesystem/path.hpp>

#include <map>
#include <memory>
#include <vector>

namespace ploutus
{
    namespace pricer
    {
        namespace strategy
        {
            class signal_dumper_t : public ploutus::i::receptor_i, public subscriber_t, public std::enable_shared_from_this<signal_dumper_t>
            {
            private:
                signal_dumper_t(std::shared_ptr<ploutus::i::sender_i> signal_server, const std::string& stime, const std::string& etime, const std::string& output_filename);

            public:
                static std::shared_ptr<signal_dumper_t> new_signal_dumper(std::shared_ptr<ploutus::i::sender_i> signal_server, const std::string& stime, const std::string& etime, const std::string& output_filename);
                
                ~signal_dumper_t(void);
                signal_dumper_t(const signal_dumper_t&) = delete;
                signal_dumper_t & operator = (const signal_dumper_t&) = delete;

            public:
                void run();
                void print_stat();
                virtual void recv(const ploutus::protobuf::msg_t& msg) override final;

            private:
                void update_signals();
                void connect(const std::string& symbol, const std::string& signal);
                
            private:
                int count_;
                ploutus::time::clock_range_t clock_range_;
                std::map<std::string, int> contract2count_;
                std::map<std::string, uint64_t> contract2lastupdate_;
                std::shared_ptr<ploutus::protobuf::storage_t> storage_;
                std::map<std::string, ploutus::signal::signal_t *> signals_;
                std::map<std::string, ploutus::signal::market_data_t *> mds_;
                std::map<std::string, std::vector<std::string>> contract2signals_;
            };
        }
    }
}

#endif
        
