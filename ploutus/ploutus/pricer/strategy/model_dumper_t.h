/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 * @author Ping Xu
 */
#ifndef __PLOUTUS_PRICER_STRATEGY_MODEL_DUMPER_T__
#define __PLOUTUS_PRICER_STRATEGY_MODEL_DUMPER_T__

#include "subscriber_t.h"
#include "../../i/sender_i.h"
#include "../../protobuf/msg_t.h"
#include "../../protobuf/storage_t.h"
#include "../../signal/signal_t.h"
#include "../../signal/market_data_t.h"
#include "../../time/clock_range_t.h"
#include <boost/filesystem/path.hpp>
#include "market_stat_t.h"

#include <memory>
#include <vector>
#include <map>
namespace ploutus
{
    namespace pricer
    {
        namespace strategy
        {
            class model_dumper_t :
                public ploutus::i::receptor_i,
                public subscriber_t,
                public std::enable_shared_from_this<model_dumper_t>
            {
            private:
                model_dumper_t(
                    std::shared_ptr<ploutus::i::sender_i> signal_server,
                    const std::string & output_filename);
            public:
                static std::shared_ptr<model_dumper_t> new_model_dumper(
                    std::shared_ptr<ploutus::i::sender_i> signal_server,
                    const std::string & output_filename);
                
                ~model_dumper_t(void);
                model_dumper_t(const model_dumper_t &) = delete;
                model_dumper_t & operator = (const model_dumper_t &) = delete;

                void run();
                virtual void recv(const ploutus::protobuf::msg_t & msg) override final;
            private:
                void update_md(const std::string & model);
                void update_signals(const std::string & model);
                void copy_signal(signal_stat_t & from, signal_stat_t & to);
            private:
                std::shared_ptr<ploutus::protobuf::storage_t> storage_;

                std::map<std::string, bool> model2type_;
                std::map<std::string, double> model2ticksize_;
                std::map<std::string, std::string> model2contract_;
                std::map<std::string, std::vector<std::string>> model2signals_;
                std::map<std::string, std::map<std::string, double>> coeffmap_;
                std::map<std::string, ploutus::signal::signal_t *> signals_;
                std::map<std::string, ploutus::signal::market_data_t *> mds_;

                std::map<std::string, signal_stat_t> last_signals_;
                std::map<std::string, signal_stat_t> cmpl_signals_;
                ploutus::time::clock_range_t clock_range_;
            };
        }
    }
}

#endif
        
