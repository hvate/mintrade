/*
 * 2026 Hvate
 * All rights reserved.
 *
 * Demo — Strategy 全链路 dry-run（录播 + Ss + Ts + regression，不成交）。
 *
 * MdReplayer -> Ss -> regression_t -> Ts -> td_dry_run_t（打印 PLC_ORD 并 REJECT）。
 * 与 demo_historical_tick_replay（TdRander 真实仿真成交）对照；
 * 与 demo_ctp_live --strategy + PLOUTUS_DEMO_DRY_RUN 的录播版等价思路。
 */

#include "demo_common.hpp"

#include <protobuf/order_t.pb.h>
#include <ploutus/time/calendar_time_t.h>
#include <ploutus/trade/trade_server_t.h>
#include <ploutus/exchange/md_replayer_t.h>
#include <ploutus/signal/signal_server_t.h>
#include <ploutus/pricer/strategy/regression_t.h>


using namespace ploutus;
using namespace ploutus::examples;
using ploutus::i::sender_i;
using ploutus::i::receptor_i;
using ploutus::protobuf::msg_t;
using ploutus::trade::trade_server_t;
using ploutus::exchange::md_replayer_t;
using ploutus::protobuf::place_order_t;
using ploutus::signal::signal_server_t;
using ploutus::protobuf::order_result_t;
using ploutus::pricer::strategy::regression_t;

namespace
{
    /** Logs place orders; responds NEW+REJECT so the strategy does not hang. */
    class td_dry_run_t final : public sender_i
    {
        public:
            void send(msg_t & req, std::shared_ptr<receptor_i> receptor) override
            {
                if (req.type == msg_t::QUE_ORD || req.type == msg_t::ABT_ORD)
                {
                    std::cout << "[dry-run] ignore msg type=" << req.type << "\n";
                    return;
                }

                if (req.type == msg_t::PLC_ORD)
                {
                    const auto & o = *static_cast<const place_order_t *>(req.buf);
                    std::cout << "[dry-run] PLC_ORD contract=" << o.contract()
                              << " price=" << o.price() << " vol=" << o.volume()
                              << " dir=" << o.direction() << "\n";
                    emit_reject(o, receptor);
                    return;
                }
                std::cout << "[dry-run] unhandled msg type=" << req.type << "\n";
            }

        private:
            static void emit_reject(const place_order_t & proto_order, const std::shared_ptr<receptor_i> & receptor)
            {
                order_result_t result;
                result.set_status(order_result_t::NEW);
                result.set_contract(proto_order.contract());
                result.set_direction(proto_order.direction());
                result.set_logical_id(proto_order.logical_id());
                result.set_remain_volume(proto_order.volume());
                result.set_target_px(proto_order.price());
                result.set_time_condition(proto_order.time_condition());

                const auto id = time::calendar_time_t::local_time().nano_since_epoch();
                result.set_timestamp(id);
                result.set_exchange_id("dry-run");
                result.set_local_id(id);
                result.set_done(false);
                msg_t rsp = {msg_t::ORD_STS, &result};
                receptor->recv(rsp);

                result.set_status(order_result_t::REJECT);
                result.set_done(true);
                receptor->recv(rsp);
            }
    };

} // namespace

int main(int argc, char ** argv)
{
    (void)argc;
    (void)argv;

    init_logging();
    print_banner("C++ demo: strategy dry-run (replay, no fills)");

    const auto tick_file = tick_replay_file();
    std::cout << "tick file      : " << tick_file << "\n";
    std::cout << "td mode        : dry-run (reject all PLC_ORD)\n";

    if (!boost::filesystem::exists(boost::filesystem::path(tick_file)))
    {
        std::cerr << "Missing tick replay file. Generate sample data:\n"
                  << "  bash scripts/run-ploutus.sh python2 src/examples/python/generate_replay_sample.py\n";
        return 1;
    }

    load_backtest_configs();

    std::vector<boost::filesystem::path> files{boost::filesystem::path(tick_file)};
    auto md = std::make_shared<md_replayer_t>(files);
    auto td = std::make_shared<td_dry_run_t>();
    auto ss = signal_server_t::new_signal_server(md, false);
    auto ts = trade_server_t::new_trade_server(td);
    auto strat = regression_t::new_strategy(strategy_name(), trading_day(), ts, ss);

    strat->start();
    const size_t ticks = md->run(0);

    std::cout << "--- result ---\n";
    std::cout << "ticks replayed : " << ticks << "\n";
    std::cout << "stopped        : " << (strat->is_stop() ? "yes" : "no") << "\n";
    strat->show_pnl();
    strat->show_position();

    return 0;
}
