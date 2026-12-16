/*
 * 2026 Hvate
 * All rights reserved.
 *
 * demo_td_console_orders — TdRander + Tcon 控制台交易（IOC 开仓单）。
 * 与 src/examples/python/tools/td_rand.py 同一条链路。
 */

#include "demo_common.hpp"

#include <ploutus/tools/td_console_t.h>
#include <ploutus/backtest/exchange/td_rander_t.h>

using namespace ploutus;
using namespace ploutus::examples;
using ploutus::exchange::td_rander_t;
using ploutus::console::td_console_t;
using ploutus::protobuf::place_order_t;

int main(int argc, char** argv)
{
    (void)argc;
    (void)argv;

    init_logging();
    print_banner("C++ demo: td console orders (Tcon)");

    const auto contract = getenv_or("PLOUTUS_ORDER_CONTRACT", "cu1612");
    const double price = std::atof(getenv_or("PLOUTUS_ORDER_PRICE", "350000").c_str());
    const int64_t volume = static_cast<int64_t>(std::atol(getenv_or("PLOUTUS_ORDER_VOLUME", "1").c_str()));
    const int loops = static_cast<int>(std::atol(getenv_or("PLOUTUS_ORDER_LOOPS", "6").c_str()));
    const double pass_rate = std::atof(getenv_or("PLOUTUS_TD_PASS_RATE", "0.5").c_str());
    const unsigned seed = static_cast<unsigned>(std::atol(getenv_or("PLOUTUS_TD_SEED", "0").c_str()));

    std::cout << "contract   : " << contract << "\n";
    std::cout << "pass_rate  : " << pass_rate << "\n";
    std::cout << "order loops: " << loops << "\n";

    auto td = std::make_shared<td_rander_t>(seed, pass_rate);
    auto console = td_console_t::new_console(td);

    for (int i = 0; i < loops; ++i)
    {
        console->place_order(
            contract,
            price,
            volume,
            place_order_t::IOC,
            place_order_t::OPEN,
            0);
    }

    std::cout << "--- result ---\n";
    std::cout << "placed " << loops << " IOC OPEN orders via td_console_t\n";
    return 0;
}
