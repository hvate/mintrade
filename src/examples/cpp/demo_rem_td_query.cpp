/*
 * 2026 Hvate
 * All rights reserved.
 *
 * Demo — REM live Td queries (position / instrument / commission).
 * Python peer: src/examples/python/rem_trade.py
 *
 * Requires PLOUTUS_BUILD_REM=ON and vendor libs under src/adapters/rem/.
 * Credentials via environment (no hardcoded accounts).
 */

#include "demo_common.hpp"

#include <td_exchange_t.h>
#include <ploutus/pricer/query_dumper_t.h>
#include <ploutus/protobuf/db_t.h>

#include <protobuf/query_t.pb.h>

#include <atomic>
#include <memory>
#include <thread>

using namespace ploutus;
using namespace ploutus::examples;
using ploutus::i::receptor_i;
using ploutus::i::sender_i;
using ploutus::pricer::query_dumper_t;
using ploutus::protobuf::db_t;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::query_commission_result;
using ploutus::protobuf::query_instrument_result;
using ploutus::protobuf::query_order_t;
using ploutus::protobuf::query_position_t;

namespace
{
    struct rem_td_config_t
    {
        std::string ip;
        std::string broker;
        std::string user;
        std::string password;
        std::string exchange;
        std::string investor;
        std::string appid;
        std::string authcode;
    };

    inline bool load_rem_td_config(rem_td_config_t & cfg, std::string & err)
    {
        cfg.ip = getenv_or("PLOUTUS_REM_TD_IP", "");
        cfg.broker = getenv_or("PLOUTUS_REM_TD_BROKER", "");
        cfg.user = getenv_or("PLOUTUS_REM_TD_USER", "");
        cfg.password = getenv_or("PLOUTUS_REM_TD_PASSWORD", "");
        cfg.exchange = getenv_or("PLOUTUS_REM_TD_EXCHANGE", "shfe");
        cfg.investor = getenv_or("PLOUTUS_REM_TD_INVESTOR", cfg.user);
        cfg.appid = getenv_or("PLOUTUS_REM_TD_APPID", "");
        cfg.authcode = getenv_or("PLOUTUS_REM_TD_AUTHCODE", "");

        if (cfg.ip.empty())
        {
            err = "PLOUTUS_REM_TD_IP is required (e.g. tcp://host:port)";
            return false;
        }

        if (cfg.user.empty() || cfg.password.empty())
        {
            err = "PLOUTUS_REM_TD_USER and PLOUTUS_REM_TD_PASSWORD are required";
            return false;
        }

        if (cfg.investor.empty())
        {
            err = "PLOUTUS_REM_TD_INVESTOR is required (defaults to PLOUTUS_REM_TD_USER)";
            return false;
        }
        return true;
    }

    inline bool contract_matches_filter(const std::string & contract, const std::string & filter)
    {
        if (filter.empty())
        {
            return true;
        }
        return contract == filter || contract.find(filter) == 0;
    }

    class rem_query_print_receptor_t final
        : public receptor_i,
          public std::enable_shared_from_this<rem_query_print_receptor_t>
    {
        public:
            explicit rem_query_print_receptor_t(std::string contract_filter)
                : contract_filter_(std::move(contract_filter))
            {
            }

            void send_query(const std::shared_ptr<sender_i> & td,
                            query_order_t::type_t kind,
                            const std::string & contract = "")
            {
                query_order_t query;
                query.set_contract(contract);
                query.set_kind(kind);
                msg_t msg{msg_t::QUE_ORD, &query};
                td->send(msg, shared_from_this());
            }

            void recv(const msg_t & msg) override
            {
                switch (msg.type)
                {
                    case msg_t::POS_STS:
                    {
                        const auto & pos = *static_cast<const query_position_t *>(msg.buf);
                        ++responses_;
                        std::cout << "[query] position entries=" << pos.info_size() << "\n";
                        for (int i = 0; i < pos.info_size(); ++i)
                        {
                            const auto & e = pos.info(i);
                            if (!contract_matches_filter(e.contract(), contract_filter_))
                            {
                                continue;
                            }

                            std::cout << "  " << e.contract()
                                      << " position=" << e.position()
                                      << " yd=" << e.ydposition()
                                      << " today=" << e.todayposition()
                                      << " cost=" << e.positioncost() << "\n";
                        }
                        break;
                    }
                    case msg_t::INSTR_STS:
                    {
                        const auto & instr = *static_cast<const query_instrument_result *>(msg.buf);
                        ++responses_;
                        int shown = 0;
                        for (int i = 0; i < instr.data_size(); ++i)
                        {
                            const auto & e = instr.data(i);
                            if (!contract_matches_filter(e.contract(), contract_filter_))
                            {
                                continue;
                            }
                            ++shown;
                            std::cout << "  " << e.contract()
                                      << " tick=" << e.pricetick()
                                      << " mult=" << e.volumemultiple()
                                      << " expire=" << e.expiredate() << "\n";
                        }

                        std::cout << "[query] instrument entries=" << instr.data_size()
                                  << " shown=" << shown;
                        if (!contract_filter_.empty())
                        {
                            std::cout << " filter=" << contract_filter_;
                        }
                        std::cout << "\n";
                        break;
                    }
                    case msg_t::COMIS_STS:
                    {
                        const auto & comm = *static_cast<const query_commission_result *>(msg.buf);
                        ++responses_;
                        std::cout << "[query] commission contract=" << comm.contract()
                                  << " succeed=" << (comm.has_succeed() ? comm.succeed() : true)
                                  << " openMoney=" << comm.openratiobymoney()
                                  << " openVol=" << comm.openratiobyvolume()
                                  << " closeMoney=" << comm.closeratiobymoney()
                                  << " closeVol=" << comm.closeratiobyvolume() << "\n";
                        break;
                    }
                    default:
                        break;
                }
            }

            int response_count() const { return responses_.load(); }

        private:
            std::string contract_filter_;
            std::atomic<int> responses_{0};
    };

    inline int query_wait_ms()
    {
        return static_cast<int>(std::atol(getenv_or("PLOUTUS_REM_QUERY_WAIT", "5").c_str()) * 1000);
    }

    inline void run_db_queries(const std::shared_ptr<sender_i> & td,
                               const std::string & db_root,
                               const std::string & contract_filter)
    {
        const auto pos_name = getenv_or("PLOUTUS_REM_QUERY_POS_FILE", "output_position");
        const auto instr_name = getenv_or("PLOUTUS_REM_QUERY_INSTR_FILE", "output_instrument");
        const auto comm_name = getenv_or("PLOUTUS_REM_QUERY_COMM_FILE", "output_commission");

        auto database = std::make_shared<db_t>(boost::filesystem::path(db_root));
        auto pos_dumper = query_dumper_t::new_query_dumper(td, database, pos_name);
        auto instr_dumper = query_dumper_t::new_query_dumper(td, database, instr_name);

        std::cout << "query db root : " << db_root << "\n";
        std::cout << "QUE_ORD       : POSITION -> " << pos_name << "\n";
        pos_dumper->query_position();
        std::this_thread::sleep_for(std::chrono::milliseconds(query_wait_ms()));

        std::cout << "QUE_ORD       : INSTR -> " << instr_name << "\n";
        instr_dumper->query_action(static_cast<int>(query_order_t::INSTR), contract_filter);
        std::this_thread::sleep_for(std::chrono::milliseconds(query_wait_ms()));

        if (!contract_filter.empty())
        {
            auto comm_dumper = query_dumper_t::new_query_dumper(td, database, comm_name);
            std::cout << "QUE_ORD       : COMMISS " << contract_filter << " -> " << comm_name << "\n";
            comm_dumper->query_contract(contract_filter);
            std::this_thread::sleep_for(std::chrono::milliseconds(query_wait_ms()));
        }

        const auto pos_path = db_root + "/" + pos_name;
        const auto instr_path = db_root + "/" + instr_name;
        std::cout << "---\n";
        if (boost::filesystem::exists(boost::filesystem::path(pos_path)))
        {
            std::cout << "position bytes : "
                      << boost::filesystem::file_size(boost::filesystem::path(pos_path))
                      << " -> " << pos_path << "\n";
        }

        if (boost::filesystem::exists(boost::filesystem::path(instr_path)))
        {
            std::cout << "instrument bytes : "
                      << boost::filesystem::file_size(boost::filesystem::path(instr_path))
                      << " -> " << instr_path << "\n";
        }

        if (!contract_filter.empty())
        {
            const auto comm_path = db_root + "/" + comm_name;
            if (boost::filesystem::exists(boost::filesystem::path(comm_path)))
            {
                std::cout << "commission bytes : "
                          << boost::filesystem::file_size(boost::filesystem::path(comm_path))
                          << " -> " << comm_path << "\n";
            }
        }
    }

    inline void run_stdout_queries(const std::shared_ptr<sender_i> & td,
                                   const std::string & contract_filter)
    {
        auto receptor = std::make_shared<rem_query_print_receptor_t>(contract_filter);

        std::cout << "QUE_ORD       : POSITION\n";
        receptor->send_query(td, query_order_t::POSITION);
        std::this_thread::sleep_for(std::chrono::milliseconds(query_wait_ms()));

        std::cout << "QUE_ORD       : INSTR\n";
        receptor->send_query(td, query_order_t::INSTR, contract_filter);
        std::this_thread::sleep_for(std::chrono::milliseconds(query_wait_ms()));

        if (!contract_filter.empty())
        {
            std::cout << "QUE_ORD       : COMMISS " << contract_filter << "\n";
            receptor->send_query(td, query_order_t::COMMISS, contract_filter);
            std::this_thread::sleep_for(std::chrono::milliseconds(query_wait_ms()));
        }

        std::cout << "---\n";
        std::cout << "responses     : " << receptor->response_count() << "\n";
    }

} // namespace

int main(int argc, char ** argv)
{
    (void)argc;
    (void)argv;

    init_logging();
    print_banner("C++ demo: REM Td query (position / instrument / commission)");

    rem_td_config_t cfg;
    std::string cfg_err;
    if (!load_rem_td_config(cfg, cfg_err))
    {
        std::cerr << cfg_err << "\n"
                  << "Example:\n"
                  << "  export PLOUTUS_REM_TD_IP=tcp://host:port\n"
                  << "  export PLOUTUS_REM_TD_BROKER=tcp://host:port\n"
                  << "  export PLOUTUS_REM_TD_USER=...\n"
                  << "  export PLOUTUS_REM_TD_PASSWORD=...\n"
                  << "  export PLOUTUS_REM_TD_EXCHANGE=shfe\n"
                  << "  export PLOUTUS_REM_TD_INVESTOR=...   # optional, defaults to USER\n"
                  << "  export PLOUTUS_REM_TD_APPID=\n"
                  << "  export PLOUTUS_REM_TD_AUTHCODE=\n"
                  << "  export PLOUTUS_CONTRACT=cu1712       # optional filter + commission\n"
                  << "  export PLOUTUS_REM_QUERY_DB=rem_query_out  # optional FileSysDb\n"
                  << "  build/bin/demo_rem_td_query\n";
        return 1;
    }

    const auto contract_filter = getenv_or("PLOUTUS_CONTRACT", "");
    const auto db_root = getenv_or("PLOUTUS_REM_QUERY_DB", "");
    const int connect_delay =
        static_cast<int>(std::atol(getenv_or("PLOUTUS_REM_CONNECT_DELAY", "3").c_str()));

    std::cout << "rem td ip     : " << cfg.ip << "\n";
    std::cout << "rem broker    : " << (cfg.broker.empty() ? "(empty)" : cfg.broker) << "\n";
    std::cout << "rem user      : " << cfg.user << "\n";
    std::cout << "rem exchange  : " << cfg.exchange << "\n";
    std::cout << "rem investor  : " << cfg.investor << "\n";
    std::cout << "output mode   : " << (db_root.empty() ? "stdout" : ("FileSysDb " + db_root)) << "\n";
    if (!contract_filter.empty())
    {
        std::cout << "contract      : " << contract_filter << "\n";
    }
    std::cout << "Python peer   : src/examples/python/rem_trade.py\n";

    auto td = std::make_shared<rem::td_exchange_t>(
        cfg.ip,
        cfg.broker,
        cfg.user,
        cfg.password,
        cfg.exchange,
        cfg.investor,
        cfg.appid,
        cfg.authcode);

    if (connect_delay > 0)
    {
        std::cout << "connect delay : " << connect_delay << "s\n";
        std::this_thread::sleep_for(std::chrono::seconds(connect_delay));
    }

    if (db_root.empty())
    {
        run_stdout_queries(td, contract_filter);
    }
    else
    {
        run_db_queries(td, db_root, contract_filter);
    }

    return 0;
}
