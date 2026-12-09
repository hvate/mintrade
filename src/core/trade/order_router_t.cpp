/*
 * 2026 Hvate
 * All rights reserved.
 *
 * order_router_t.cpp — 回报路由实现
 */

#include "order_router_t.h"

namespace ploutus
{
    namespace trade
    {
    void order_router_t::add(const uint64_t id, const std::shared_ptr<receptor_i>& receptor)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        receptors_[id] = receptor;
    }


    bool order_router_t::has_receptor_for_test(const uint64_t id) const
    {
        std::unique_lock<std::mutex> lock(mutex_);
        return receptors_.find(id) != receptors_.end();
    }


    bool order_router_t::owns(uint64_t id, const std::shared_ptr<receptor_i>& receptor) const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto it = receptors_.find(id);
        return receptor && it != receptors_.end() && it->second.lock() == receptor;
    }

    void order_router_t::remove(const uint64_t id)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        receptors_.erase(id);
    }


    void order_router_t::route(const order_result_t& result)
    {
        std::shared_ptr<receptor_i> receptor;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            const auto it = receptors_.find(result.local_id());
            if (it != receptors_.end())
            {
                receptor = it->second.lock();
            }

            if (result.done())
            {
                receptors_.erase(result.local_id());
            }
        }

        if (receptor)
        {
            msg_t ack = { msg_t::ORD_STS, const_cast<order_result_t*>(&result) };
            receptor->recv(ack);
        }
    }
    } // namespace trade
} // namespace ploutus
