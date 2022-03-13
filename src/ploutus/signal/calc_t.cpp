/* 2016 Zhenyu Wu & Ping Xu
 * All rights reserved.
 */
#include "calc_t.h"
#include "algorithm/bv_t.h"
#include "algorithm_factory_t.h"
#include "algorithm/algorithm_i.h"

#include "src/ploutus/time/utils.h"
#include "src/ploutus/log/logger_t.h"
#include "src/ploutus/protobuf/signal_t.pb.h"
#include "src/ploutus/utils/signal_parser_t.h"
#include "src/ploutus/utils/symbol_parser_t.h"
#include "src/ploutus/protobuf/market_data_t.pb.h"
#include "src/ploutus/protobuf/subscription_t.pb.h"

#include <list>
#include <math.h>

using namespace ploutus::signal;
using ploutus::log::logger_t;
using ploutus::i::receptor_i;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::signal_t;
using ploutus::time::nano_to_string;
using ploutus::utils::signal_parser_t;
using ploutus::utils::symbol_parser_t;
using ploutus::signal::algorithm::bv_t;
using ploutus::protobuf::market_data_t;
using ploutus::protobuf::subscription_t;
using ploutus::signal::algorithm::algorithm_i;
using ploutus::protobuf::subscription_result_t;
using ploutus::protobuf::unsubscription_result_t;

static const char * const _LOG = "[SignalCalc]: ";

class calc_t::imp_t
{
    public:
        imp_t(const std::string& signal_name)
            : state_(kNotReady),
              signal_(new signal_t),
              algorithm_(algorithm_factory_t::create(signal_name))
        {
            signal_->set_name(signal_name);
            signal_->set_time(0L);
            signal_->set_local_time(0L);
            signal_->set_value(NAN);
            signal_->set_contract("");
            if (!signal_parser_t::has_dep(signal_name))
            {
                state_ |= kDepReady;
            }
        }

        void recv(const protobuf::msg_t& msg)
        {
            switch (msg.type)
            {
                case msg_t::ACK_MKT:
                {
                    handle_result(*reinterpret_cast<const subscription_result_t*>(msg.buf));
                }
                return;

                case msg_t::PUB_MKT:
                {
                    handle_data(*reinterpret_cast<const market_data_t*>(msg.buf));
                }
                return;

                default:
                    logger_t::warn("recv unexpected type msg {}", _LOG);
                    return;
            }
        }

        void add(const std::shared_ptr<receptor_i> & receptor)
        {
            subscription_result_t result;
            result.set_name(signal_->name());
            msg_t ack = {msg_t::ACK_SIG, &result};
            std::mutex mutex_;
            std::unique_lock<std::mutex> lock(mutex_);
            if (state_ & kError)
            {
                result.set_is_accept(false);
                receptor->recv(ack);
                return;
            }
            else if(state_ == kAllReady)
            {
                result.set_is_accept(true);
                receptor->recv(ack);
            }
            receptors_.push_back(receptor);
        }

        void del(const std::set<std::shared_ptr<receptor_i>> & receptors)
        {
            std::mutex mutex_;
            std::unique_lock<std::mutex> lock(mutex_);
            for (auto &receptor : receptors)
            {
                receptors_.erase(remove(receptors_.begin(), receptors_.end(), receptor), receptors_.end());
            }
        }

        bool empty()
        {
            std::mutex mutex_;
            std::unique_lock<std::mutex> lock(mutex_);
            return receptors_.empty();
        }

    private:
        void ack_sig(bool is_accept = true)
        {
            subscription_result_t result;
            result.set_name(signal_->name());
            result.set_is_accept(is_accept);
            msg_t ack = {msg_t::ACK_SIG, &result};
            for (auto & receptor : receptors_)
            {
                receptor->recv(ack);
            }
        }

        void pub_sig()
        {
            msg_t pub = {msg_t::PUB_SIG, signal_.get()};
            if (state_ == kAllReady)
            {
                for (auto & receptor : receptors_)
                {
                    receptor->recv(pub);
                }
            }
        }

        void handle_result(const subscription_result_t & result)
        {
            if (state_ == kAllReady)
            {
                return;
            }

            std::mutex mutex_;
            std::unique_lock<std::mutex> lock(mutex_);
            if (state_ == kAllReady)
            {
                return;
            }

            if (!result.is_accept())
            {
                state_ |= kError;
                ack_sig(false);
                return;
            }

            bool is_src = (symbol_parser_t::get_contract(signal_parser_t::get_port(signal_->name())) == result.name());
            state_ |= is_src ? kSrcReady : kDepReady;
            if (state_ == kAllReady)
            {
                ack_sig();
            }
        }

        void handle_data(const market_data_t &md)
        {
            if (state_ & kError)
            {
                // the signal is NOT ready but md is comming
                // normally it is because src/dep is not ready but the other one is comming
                logger_t::warn("{} signal_calc {} recv mkt data before ACK_MKT stat_ {}"
                               "contract {} timestamp {} "
                               "open {} high {} low {} last {} "
                               "volume {} bid {}@{} ask {}@{}",
                               _LOG, signal_->name(), state_,
                               md.contract(), nano_to_string(md.timestamps().exchange()),
                               md.open_price(), md.highest_price(), md.lowest_price(), md.lastprice(),
                               md.volume(), md.bid(0).volume(), md.bid(0).price(),
                               md.ask(0).volume(), md.ask(0).price());
            }

            std::unique_lock<std::mutex> lock(mutex_);
            algorithm_->process(md);
            // state_ != kAllReady means strategy didn't receive ACK_SIG
            // pub_sig() in this case may cause unexpected result!
            if (algorithm_->is_ready() && state_ == kAllReady)
            {
                signal_->set_value(algorithm_->get_val());
                signal_->set_time(md.timestamps().exchange());
                signal_->set_local_time(md.timestamps().dataserver());
                signal_->set_contract(md.contract());
                pub_sig();
            }
        }

    private:
        enum 
        {
            kNotReady = 0x0,
            kSrcReady = 0x1,
            kDepReady = 0x2,
            kAllReady = 0x3,
            kError = 0x4
        };
        int state_;

        std::list<std::shared_ptr<receptor_i>> receptors_;
        std::shared_ptr<signal_t> signal_;
        std::shared_ptr<algorithm_i> algorithm_;
        std::mutex mutex_; 
};


calc_t::calc_t(const std::string & signal_name)
    : imp_(new imp_t(signal_name))
{
}

calc_t::~calc_t()
{
}

void calc_t::recv(const protobuf::msg_t & msg)
{
    imp_->recv(msg);
}

void calc_t::add(const std::shared_ptr<receptor_i> & receptor)
{
    imp_->add(receptor);
}

void calc_t::del(const std::set<std::shared_ptr<receptor_i>> & receptors)
{
    imp_->del(receptors);
}

bool calc_t::empty()
{
    return imp_->empty();
}


