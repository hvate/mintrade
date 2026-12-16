/*
 * 2026 Hvate
 * All rights reserved.
 *
 * demo_query_mock_td — 模拟 Td：响应 query_dumper_t 的 QUE_ORD（COMMISS / POSITION），无需 CTP 凭证。
 * 供 demo_query_dumper_* 在无柜台环境下落盘查询结果。
 */
#ifndef PLOUTUS_EXAMPLES_DEMO_QUERY_MOCK_TD_HPP
#define PLOUTUS_EXAMPLES_DEMO_QUERY_MOCK_TD_HPP

#include <protobuf/query_t.pb.h>
#include <ploutus/protobuf/msg_t.h>
#include <ploutus/interface/sender_i.h>
#include <ploutus/interface/receptor_i.h>

#include <memory>
#include <string>
#include <iostream>

namespace ploutus
{
    namespace examples
    {
    using ploutus::i::sender_i;
    using ploutus::i::receptor_i;
    using ploutus::protobuf::msg_t;
    using ploutus::protobuf::query_order_t;
    using ploutus::protobuf::query_position_t;
    using ploutus::protobuf::query_commission_result;

    /** 模拟柜台：仅处理 QUE_ORD，回 COMIS_STS / POS_STS。 */
    class query_mock_td_t final : public sender_i
    {
        public:
            void send(msg_t& req, std::shared_ptr<receptor_i> receptor) override
            {
                if (req.type != msg_t::QUE_ORD)
                {
                    std::cout << "[mock-td] ignore msg type=" << req.type << "\n";
                    return;
                }

                const auto& query = *static_cast<const query_order_t*>(req.buf);
                if (query.kind() == query_order_t::COMMISS)
                {
                    query_commission_result result;
                    result.set_contract(query.contract());
                    result.set_succeed(true);
                    result.set_closeratiobymoney(0.0001);
                    result.set_openratiobymoney(0.0001);
                    msg_t rsp{msg_t::COMIS_STS, &result};
                    receptor->recv(rsp);
                    std::cout << "[mock-td] COMIS_STS contract=" << query.contract() << "\n";
                    return;
                }

                if (query.kind() == query_order_t::POSITION)
                {
                    query_position_t result;
                    auto* info = result.add_info();
                    info->set_contract("rb1705");
                    info->set_position(2);
                    info->set_ydposition(1);
                    info->set_todayposition(1);
                    info->set_positionprofit(120.5);
                    msg_t rsp{msg_t::POS_STS, &result};
                    receptor->recv(rsp);
                    std::cout << "[mock-td] POS_STS rows=" << result.info_size() << "\n";
                    return;
                }

                std::cout << "[mock-td] unsupported query kind=" << query.kind() << "\n";
            }
    };

    } // namespace examples
} // namespace ploutus

#endif
