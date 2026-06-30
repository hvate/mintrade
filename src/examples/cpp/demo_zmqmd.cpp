/*
 * 2026 Hvate
 * All rights reserved.
 *
 * Demo — ZeroMQ market data client (ZmqMd -> TickDumper).
 *
 * ZmqMd (zmq::md_exchange_t) -> TickDumper -> FileSysDb.
 * Same pipeline as src/examples/python/zmqmd.py.
 *
 * Prerequisite: demo_zmqsvr / zmqsvr.py with matching PUB/SVR addresses (see zmqaddr.py).
 *
 * Tick files are stored under PLOUTUS_ZMQ_DB / <trading_day> (YYYYMMDD). When
 * PLOUTUS_TRADING_DAY is unset, the day defaults to the local calendar date at startup.
 */

#include "demo_common.hpp"
#include <zmq/md_exchange_t.h>
#include <ploutus/interface/receptor_i.h>
#include <ploutus/protobuf/db_t.h>
#include <ploutus/protobuf/msg_t.h>
#include <protobuf/market_data_t.pb.h>
#include <protobuf/subscription_t.pb.h>

#include <memory>
#include <thread>

using namespace ploutus;
using namespace ploutus::examples;
using ploutus::protobuf::db_t;
using ploutus::protobuf::market_data_t;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::subscription_t;

namespace
{
    /** TickDumper that keys FileSysDb paths on trading_day(), not md.tradingday(). */
    class tick_dumper_day_t final : public i::receptor_i
    {
        public:
            using db_ptr_t = std::shared_ptr<db_t>;
            using storage_ptr_t = std::shared_ptr<protobuf::storage_t>;

            static std::shared_ptr<tick_dumper_day_t> new_tick_dumper(
                std::shared_ptr<i::sender_i> sender, db_ptr_t db, const std::string & instr, int level)
            {
                subscription_t subscription;
                subscription.set_name(instr);
                subscription.set_data_type(level);
                subscription.set_is_local(false);

                msg_t msg = {msg_t::SUB_MKT, &subscription};
                auto dumper = std::shared_ptr<tick_dumper_day_t>(new tick_dumper_day_t(db));
                sender->send(msg, dumper);
                return dumper;
            }

            void recv(const msg_t & msg) override final
            {
                if (msg.type != msg_t::PUB_MKT)
                {
                    return;
                }

                const market_data_t & md = *static_cast<const market_data_t *>(msg.buf);
                const auto date = trading_day();
                if (date != date_)
                {
                    storage_ = db_->get_storage(date);
                    date_ = date;
                }

                storage_->append(md);
            }

        private:
            explicit tick_dumper_day_t(db_ptr_t db) : db_(std::move(db)) {}

            db_ptr_t db_;
            std::string date_;
            storage_ptr_t storage_;
    };

} // namespace

int main(int argc, char ** argv)
{
    (void)argc;
    (void)argv;

    ensure_trading_day_is_today();
    init_logging();
    print_banner("C++ demo: ZeroMQ market data client (TickDumper)");

    const auto pub_addr = getenv_or("PLOUTUS_ZMQ_PUB_ADDR", "ipc://zmq_pub");
    const auto svr_addr = getenv_or("PLOUTUS_ZMQ_SVR_ADDR", "ipc://zmq_svr");
    const auto db_root = getenv_or("PLOUTUS_ZMQ_DB", "zmq_futures");
    const auto instr_path = instrs_file();
    const int level = static_cast<int>(std::atol(getenv_or("PLOUTUS_DUMP_LEVEL", "1").c_str()));
    const int connect_delay =
        static_cast<int>(std::atol(getenv_or("PLOUTUS_ZMQ_CONNECT_DELAY", "1").c_str()));
    const int status_interval =
        static_cast<int>(std::atol(getenv_or("PLOUTUS_STATUS_INTERVAL", "60").c_str()));

    std::cout << "zmq pub addr  : " << pub_addr << "\n";
    std::cout << "zmq svr addr  : " << svr_addr << "\n";
    std::cout << "db root       : " << db_root << "\n";
    std::cout << "output day    : " << trading_day() << " (PLOUTUS_TRADING_DAY or local today)\n";
    std::cout << "instrs file   : " << instr_path << "\n";
    std::cout << "dump level    : " << level << "\n";

    if (!boost::filesystem::exists(boost::filesystem::path(instr_path)))
    {
        std::cerr << "Missing instrs file: " << instr_path << "\n"
                  << "Create one (see src/examples/python/instrs.txt), set PLOUTUS_INSTRS_FILE,\n"
                  << "or set PLOUTUS_CONFIG_DIR to the directory containing instrs.txt.\n";
        return 1;
    }

    const auto instrs = load_instrs(instr_path);
    if (instrs.empty())
    {
        std::cerr << "No instruments in " << instr_path << "\n";
        return 1;
    }

    auto md = std::make_shared<zmq::md_exchange_t>(pub_addr, svr_addr);
    if (connect_delay > 0)
    {
        std::this_thread::sleep_for(std::chrono::seconds(connect_delay));
    }

    auto db = std::make_shared<db_t>(boost::filesystem::path(db_root));

    std::vector<std::shared_ptr<tick_dumper_day_t>> dumpers;
    dumpers.reserve(instrs.size());
    for (const auto & instr : instrs)
    {
        std::cout << "subscribe     : " << instr << " (level " << level << ")\n";
        dumpers.push_back(tick_dumper_day_t::new_tick_dumper(md, db, instr, level));
    }

    std::cout << "listening for market data (Ctrl+C to stop)...\n";
    std::cout << "Prerequisite: build/ploutus/demo_zmqsvr  (or zmqsvr.py)\n";

    while (true)
    {
        std::this_thread::sleep_for(std::chrono::seconds(status_interval > 0 ? status_interval : 60));
    }

    return 0;
}
