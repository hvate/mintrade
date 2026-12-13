/*
 * 2026 Hvate
 * All rights reserved.
 *
 * Demo — PricerX-style callback pricer on replayed ticks.
 *
 * MdReplayer + TdRander -> callback_pricer_t (subscribe + place_order).
 * Same pipeline as src/examples/python/backtest/test_pricerx.py.
 */

#include "demo_common.hpp"

#include <ploutus/backtest/exchange/td_rander_t.h>
#include <ploutus/backtest/exchange/md_replayer_t.h>
#include <ploutus/pricer/callback_pricer_t.h>

using namespace ploutus;
using namespace ploutus::examples;
using ploutus::exchange::td_rander_t;
using ploutus::protobuf::market_data_t;
using ploutus::exchange::md_replayer_t;
using ploutus::pricer::callback_pricer_t;

using ploutus::protobuf::msg_t;
using ploutus::protobuf::place_order_t;
using ploutus::protobuf::order_result_t;
using ploutus::protobuf::subscription_result_t;

namespace
{
    void on_response(uint32_t type, const char* data, size_t size)
    {
        std::string payload(data, size);
        switch (type)
        {
            case msg_t::PUB_MKT:
            {
                market_data_t md;
                if (md.ParseFromString(payload))
                {
                    std::cout << "[PUB_MKT] " << md.contract() << " last=" << md.lastprice() << "\n";
                }
                break;
            }

            case msg_t::ACK_MKT:
            {
                subscription_result_t result;
                if (result.ParseFromString(payload))
                {
                    std::cout << "[ACK_MKT] accept=" << result.is_accept() << "\n";
                }
                break;
            }

            case msg_t::ORD_STS:
            {
                order_result_t result;
                if (result.ParseFromString(payload))
                {
                    std::cout << "[ORD_STS] contract=" << result.contract()
                              << " status=" << result.status() << "\n";
                }
                break;
            }

            default:
                std::cout << "[msg type=" << type << "] bytes=" << size << "\n";
                break;
        }
    }

} // namespace

int main(int argc, char** argv)
{
    (void)argc;
    (void)argv;

    init_logging();
    print_banner("C++ demo: callback pricer (PricerX)");

    const auto tick_file = legacy_tick_replay_file();
    const auto contract = dump_contract();

    std::cout << "tick file : " << tick_file << "\n";
    std::cout << "contract  : " << contract << "\n";

    if (!boost::filesystem::exists(boost::filesystem::path(tick_file)))
    {
        std::cerr << "Missing tick replay file: " << tick_file << "\n";
        return 1;
    }

    const double pass_rate = std::atof(getenv_or("PLOUTUS_TD_PASS_RATE", "1.0").c_str());
    const unsigned seed = static_cast<unsigned>(std::atol(getenv_or("PLOUTUS_TD_SEED", "0").c_str()));

    std::vector<boost::filesystem::path> files{boost::filesystem::path(tick_file)};
    auto td = std::make_shared<td_rander_t>(seed, pass_rate);
    auto md = std::make_shared<md_replayer_t>(files);
    auto pricer = std::make_shared<callback_pricer_t>(md, td, &on_response);

    pricer->subscribe(contract, 1);
    const size_t ticks = md->run(0);
    pricer->place_order(
        contract,
        100.0,
        100,
        place_order_t::OPEN,
        place_order_t::IOC);

    std::cout << "--- result ---\n";
    std::cout << "ticks replayed : " << ticks << "\n";

    pricer->kill();
    return 0;
}
