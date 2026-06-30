/*
 * 2026 Hvate
 * All rights reserved.
 *
 * Demo — cond_trader_t 条件单最小用法（MdReplayer + TdRander，无需 CTP）。
 *
 * 对应 Python prc.CondTrader(md, td, …) 录播路径；默认条件 ">0" + mode "bi" 立即报单，
 * 设置 PLOUTUS_COND_MODE=wait 时改为订阅行情后按价格条件触发。
 */

#include "demo_common.hpp"

#include <ploutus/exchange/md_replayer_t.h>
#include <ploutus/exchange/td_rander_t.h>
#include <ploutus/pricer/cond_trader_t.h>

#include <atomic>

using namespace ploutus;
using namespace ploutus::examples;
using ploutus::exchange::md_replayer_t;
using ploutus::exchange::td_rander_t;
using ploutus::pricer::cond_trader_t;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::place_order_t;

namespace
{
    class order_tap_t : public ploutus::i::sender_i
    {
        public:
            explicit order_tap_t(std::shared_ptr<td_rander_t> inner)
                : inner_(std::move(inner))
            {
            }

            int orders_sent() const { return orders_sent_.load(); }

            void send(msg_t & req, std::shared_ptr<ploutus::i::receptor_i> receptor) override
            {
                if (req.type == msg_t::PLC_ORD)
                {
                    orders_sent_.fetch_add(1);
                    const auto * ord = static_cast<const place_order_t *>(req.buf);
                    std::cout << "[cond_trader] PLC_ORD contract=" << ord->contract()
                              << " price=" << ord->price()
                              << " volume=" << ord->volume() << "\n";
                }

                inner_->send(req, receptor);
            }

        private:
            std::shared_ptr<td_rander_t> inner_;
            std::atomic<int> orders_sent_{0};
    };

    std::string cond_contract()
    {
        return getenv_or("PLOUTUS_COND_CONTRACT", "rb1705");
    }

} // namespace

int main(int argc, char ** argv)
{
    (void)argc;
    (void)argv;

    init_logging();
    print_banner("C++ demo: cond_trader (conditional order)");

    const auto tick_file = tick_replay_file();
    const auto contract = cond_contract();
    const auto price_cond = getenv_or("PLOUTUS_COND_PRICE", ">0");
    const auto trade_price = getenv_or("PLOUTUS_COND_TRADE_PRICE", "3200");
    const auto mode = getenv_or("PLOUTUS_COND_MODE", "bi");
    const uint64_t volume = static_cast<uint64_t>(
        std::max<int64_t>(1, std::atol(getenv_or("PLOUTUS_COND_VOLUME", "1").c_str())));
    const double pass_rate = std::atof(getenv_or("PLOUTUS_TD_PASS_RATE", "1.0").c_str());
    const unsigned seed = static_cast<unsigned>(std::atol(getenv_or("PLOUTUS_TD_SEED", "0").c_str()));

    std::cout << "tick file    : " << tick_file << "\n";
    std::cout << "contract     : " << contract << "\n";
    std::cout << "price_cond   : " << price_cond << "\n";
    std::cout << "trade_price  : " << trade_price << "\n";
    std::cout << "mode         : " << mode << "\n";
    std::cout << "volume       : " << volume << "\n";

    if (!boost::filesystem::exists(boost::filesystem::path(tick_file)))
    {
        std::cerr << "Missing tick replay file. Generate sample:\n"
                  << "  ./build/ploutus/demo_generate_replay_sample\n";
        return 1;
    }

    auto td_inner = std::make_shared<td_rander_t>(seed, pass_rate);
    auto td = std::make_shared<order_tap_t>(td_inner);

    std::vector<boost::filesystem::path> files{boost::filesystem::path(tick_file)};
    auto md = std::make_shared<md_replayer_t>(files);

    const int orders_before = td->orders_sent();
    auto trader = cond_trader_t::new_cond_trader(
        md, td, contract, price_cond, volume, trade_price, mode);

    const size_t ticks = md->run(0);

    std::cout << "--- result ---\n";
    std::cout << "ticks replayed : " << ticks << "\n";
    std::cout << "orders sent    : " << td->orders_sent() << "\n";

    if (td->orders_sent() <= orders_before)
    {
        std::cerr << "ERROR: cond_trader did not emit any PLC_ORD\n";
        return 1;
    }

    (void)trader;
    return 0;
}
