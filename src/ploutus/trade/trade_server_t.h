#ifndef __PLOUTUS_OMS_TRADE_SERVER_T__
#define __PLOUTUS_OMS_TRADE_SERVER_T__

#include "position_manage_t.h"
#include "strategy_manager_t.h"
#include "src/ploutus/i/sender_i.h"
#include "src/ploutus/i/receptor_i.h"
#include "src/ploutus/protobuf/msg_t.h"
#include "src/ploutus/protobuf/order_t.pb.h"
#include "src/ploutus/protobuf/query_t.pb.h"

#include <map>
#include <mutex>

namespace ploutus
{
    namespace trade
    {
        class trade_server_t : public i::sender_i, public i::receptor_i, public std::enable_shared_from_this<trade_server_t>
        {
        private:
            trade_server_t(std::shared_ptr<i::sender_i> td, bool allow_close_today);

        public:
            static std::shared_ptr<trade_server_t> new_trade_server(std::shared_ptr<i::sender_i> td, bool allow_close_today = true);
            ~trade_server_t(void);
            trade_server_t(const trade_server_t&) = delete;
            trade_server_t & operator = (const trade_server_t&) = delete;

        public:
            void init_query();
            void reload_config();
            void reload_position();
            void reset_margin(long);
            void print_positions(const std::string& contract);
            virtual void recv(const protobuf::msg_t& msg) override final;
            virtual void send(protobuf::msg_t& msg, std::shared_ptr<i::receptor_i> receptor) final;

        private:
            void del_result(const uint64_t id);
            bool know_id(const uint64_t from_id);
            uint64_t rget_id(const uint64_t to_id);
            uint64_t get_id(const uint64_t from_id);
            void clean_idmap(const uint64_t from_id);
            protobuf::order_result_t& get_result(const uint64_t id);
            void map_id(const uint64_t from_id, const uint64_t to_id);

        private:
            std::shared_ptr<i::sender_i> td_;
            bool query_pos_ = false; //not thread safe
            bool query_cap_ = false; //not thread safe
            std::shared_ptr<position_manage_t> pm_;
            std::shared_ptr<strategy_manager_t> sm_;
            // TODO:
            // std::map<std::string, std::shared_ptr<i::receptor_i>> strat_name2strat_;
            std::recursive_mutex mutex_;
            std::map<uint64_t, uint64_t> idmap_;
            std::map<uint64_t, uint64_t> ridmap_;
            std::map<uint64_t, protobuf::order_result_t> id2result_;
        };
    }
}
	
#endif

