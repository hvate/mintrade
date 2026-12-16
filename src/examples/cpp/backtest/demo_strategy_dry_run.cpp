/*
 * 2026 Hvate
 * All rights reserved.
 *
 * demo_strategy_dry_run — 策略全链路空跑（录播 + Ss + Ts + regression，不成交）。
 *
 * MdReplayer -> Ss -> regression_t -> Ts -> td_dry_run_t（打印 PLC_ORD 并 REJECT）。
 * 与 demo_historical_tick_replay（TdRander 真实仿真成交）对照；
 * 相当于 demo_ctp_live 的链路换成录播行情、Td 只打印不下单（demo_ctp_live 本身只做实盘）。
 */

#include "demo_common.hpp"

#include <protobuf/order_t.pb.h>
#include <ploutus/time/calendar_time_t.h>
#include <ploutus/trade/server/trade_server_t.h>
#include <ploutus/backtest/exchange/md_replayer_t.h>
#include <ploutus/signal/signal_server_t.h>
#include <ploutus/pricer/strategy/regression_t.h>
#include <ploutus/runtime/engine_t.h>

using namespace ploutus;
using namespace ploutus::examples;
using ploutus::i::sender_i;
using ploutus::i::receptor_i;
using ploutus::trade::trade_server_t;
using ploutus::runtime::engine_t;
using ploutus::exchange::md_replayer_t;
using ploutus::signal::signal_server_t;
using ploutus::pricer::strategy::regression_t;

using ploutus::protobuf::msg_t;
using ploutus::protobuf::place_order_t;
using ploutus::protobuf::order_result_t;

namespace
{
    // 只打报单日志，回 NEW + REJECT，策略不会一直等回报
    class td_dry_run_t final : public sender_i
    {
        public:
            void send(msg_t& req, std::shared_ptr<receptor_i> receptor) override
            {
                if (req.type == msg_t::QUE_ORD || req.type == msg_t::ABT_ORD)
                {
                    std::cout << "[dry-run] ignore msg type=" << req.type << "\n";
                    return;
                }

                if (req.type == msg_t::PLC_ORD)
                {
                    const auto& o = *static_cast<const place_order_t*>(req.buf);
                    std::cout << "[dry-run] PLC_ORD contract=" << o.contract()
                              << " price=" << o.price() << " vol=" << o.volume()
                              << " dir=" << o.direction() << "\n";
                    emit_reject(o, receptor);
                    return;
                }
                std::cout << "[dry-run] unhandled msg type=" << req.type << "\n";
            }

        private:
            static void emit_reject(const place_order_t& proto_order, const std::shared_ptr<receptor_i>& receptor)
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

int main(int argc, char** argv)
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
                  << "  bash scripts/run-ploutus.sh python2 src/examples/python/backtest/generate_replay_sample.py\n";
        return 1;
    }

    load_backtest_configs();

    std::vector<boost::filesystem::path> files{boost::filesystem::path(tick_file)};
    // 各组件登记到 engine，main 返回前按依赖顺序关停（提前 return 时由析构兜底）
    engine_t engine;
    auto md = engine.add(engine_t::role_t::md, std::make_shared<md_replayer_t>(files), "md_replayer");
    auto td = engine.add(engine_t::role_t::td, std::make_shared<td_dry_run_t>(), "td_dry_run");
    auto ss = engine.add(engine_t::role_t::signal, signal_server_t::new_signal_server(md, false), "ss");
    auto ts = engine.add(engine_t::role_t::trade, trade_server_t::new_trade_server(td), "ts");
    auto strat = engine.add(engine_t::role_t::strategy,
                            regression_t::new_strategy(strategy_name(), trading_day(), ts, ss), strategy_name());

    strat->start();
    const size_t ticks = md->run(0);
    // 回放在本线程同步推送，Ts 在自己的线程上处理订单：等它处理完排队的单，汇总才完整
    ts->wait_idle();

    std::cout << "--- result ---\n";
    std::cout << "ticks replayed : " << ticks << "\n";
    std::cout << "stopped        : " << (strat->is_stop() ? "yes" : "no") << "\n";
    strat->show_pnl();
    strat->show_position();

    engine.shutdown();
    return 0;
}
