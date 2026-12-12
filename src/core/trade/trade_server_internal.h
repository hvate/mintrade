/*
 * 2026 Hvate
 * All rights reserved.
 *
 * trade_server_internal.h — trade_server_t 各实现文件共用的内部定义，不对外安装、不被其他模块包含。
 */
#ifndef __PLOUTUS_OMS_TRADE_SERVER_INTERNAL__
#define __PLOUTUS_OMS_TRADE_SERVER_INTERNAL__

#include "trade_server_t.h"

#include <memory>
#include <cstdint>
#include <utility>

namespace ploutus
{
    namespace trade
    {
        namespace detail
        {
            // Ts 单号：进程内唯一、单调递增
            uint64_t next_order_id();

            // 让下一个 Ts 单号不小于 next（打开订单流水后续编）
            void seed_order_ids(uint64_t next);

            // 回报经转发接收方时，按原下单者归属订单
            std::shared_ptr<i::receptor_i> order_owner(const std::shared_ptr<i::receptor_i>& receptor);
        } // namespace detail

        /**
         * Ts 交给柜台的接收方，把柜台线程上的回调转成 mailbox 命令。
         *   order          一笔本 Ts 订单的回报（ORD_STS）
         *   snapshot       启动查询结果（POS_STS / CUSCAP_STS / PLCORD_STS）与外部委托推送（ORD_STS）
         *   adopted_cancel 接管旧单撤单（EXT_ABT）的应答，只关心 CANCEL_REJECTED
         */
        class trade_server_t::td_receptor_t final : public i::receptor_i
        {
            public:
                enum class role_t { order, snapshot, adopted_cancel };

                td_receptor_t(std::weak_ptr<trade_server_t> server, role_t role, uint64_t ts_id = 0)
                  : server_(std::move(server)), role_(role), ts_id_(ts_id)
                {
                }

                void recv(const protobuf::msg_t& message) override
                {
                    const auto server = server_.lock();
                    if (!server)
                    {
                        return;
                    }

                    switch (role_)
                    {
                        case role_t::order:
                            if (message.type == protobuf::msg_t::ORD_STS)
                            {
                                server->post_order_report(ts_id_, report_of(message));
                            }
                            break;

                        case role_t::snapshot:
                            on_snapshot_message(*server, message);
                            break;

                        case role_t::adopted_cancel:
                            if (message.type == protobuf::msg_t::ORD_STS
                                && report_of(message).status() == protobuf::order_result_t::CANCEL_REJECTED)
                            {
                                auto copy = std::make_shared<protobuf::order_result_t>(report_of(message));
                                server->post([raw = server.get(), copy] { raw->handle_adopted_cancel_rejected(*copy); });
                            }
                            break;
                    }
                }

            private:
                static const protobuf::order_result_t& report_of(const protobuf::msg_t& message)
                {
                    return *static_cast<const protobuf::order_result_t*>(message.buf);
                }

                static void on_snapshot_message(trade_server_t& server, const protobuf::msg_t& message)
                {
                    switch (message.type)
                    {
                        case protobuf::msg_t::ORD_STS:
                            // 柜台推来的外部委托（非本 Ts 下单，或上次运行留下的）
                            server.post_external_order_report(report_of(message));
                            break;

                        case protobuf::msg_t::POS_STS:
                        case protobuf::msg_t::CUSCAP_STS:
                        case protobuf::msg_t::PLCORD_STS:
                        case protobuf::msg_t::TD_SESSION:
                            server.recv(message);
                            break;

                        default:
                            break;
                    }
                }

                std::weak_ptr<trade_server_t> server_;
                role_t role_;
                uint64_t ts_id_;
        };
    } // namespace trade
} // namespace ploutus

#endif
