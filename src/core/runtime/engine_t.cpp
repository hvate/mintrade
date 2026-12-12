/*
 * 2026 Hvate
 * All rights reserved.
 *
 * engine_t.cpp — 运行时组装与关停。
 */

#include "engine_t.h"

#include "ploutus/log/logger_t.h"

#include <chrono>
#include <stdexcept>

namespace ploutus
{
    namespace runtime
    {
        namespace
        {
            const char* const k_log_tag = "[engine]";

            const engine_t::role_t k_shutdown_order[] = {
                engine_t::role_t::strategy,
                engine_t::role_t::md,
                engine_t::role_t::signal,
                engine_t::role_t::trade,
                engine_t::role_t::td,
            };
        } // namespace

        engine_t::~engine_t()
        {
            shutdown();
        }

        const char* engine_t::role_name(const role_t role)
        {
            switch (role)
            {
                case role_t::strategy: return "strategy";
                case role_t::md:       return "md";
                case role_t::signal:   return "signal";
                case role_t::trade:    return "trade";
                case role_t::td:       return "td";
            }
            return "unknown";
        }

        void engine_t::add_component(const role_t role, const std::string& name, std::shared_ptr<void> owner, i::lifecycle_i* lifecycle)
        {
            if (!owner)
            {
                throw std::invalid_argument(std::string(k_log_tag) + " add: null component role=" + role_name(role));
            }

            std::lock_guard<std::mutex> lock(mutex_);
            if (state_ != state_t::running)
            {
                throw std::logic_error(std::string(k_log_tag) + " add after shutdown role=" + role_name(role) + " name=" + name);
            }
            entries_.push_back(entry_t{ role, name, std::move(owner), lifecycle });
        }

        void engine_t::shutdown()
        {
            std::vector<entry_t> entries;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                if (state_ != state_t::running)
                {
                    return;
                }
                state_ = state_t::shutting_down;
                entries.swap(entries_);
            }

            PLOUTUS_LOGI("{} shutdown begin components={}", k_log_tag, entries.size());
            for (const auto role : k_shutdown_order)
            {
                for (auto it = entries.rbegin(); it != entries.rend(); ++it)
                {
                    if (it->role != role || !it->lifecycle)
                    {
                        continue;
                    }

                    const auto begin = std::chrono::steady_clock::now();
                    try
                    {
                        it->lifecycle->shutdown();
                        const auto cost = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - begin);
                        PLOUTUS_LOGI("{} shutdown done role={} name={} cost_ms={}", k_log_tag, role_name(role), it->name, cost.count());
                    }
                    catch (const std::exception& error)
                    {
                        PLOUTUS_LOGE("{} shutdown failed role={} name={} error={}", k_log_tag, role_name(role), it->name, error.what());
                    }
                    catch (...)
                    {
                        PLOUTUS_LOGE("{} shutdown failed role={} name={} error=unknown", k_log_tag, role_name(role), it->name);
                    }
                }
            }

            // 线程都已停下，析构在本线程上发生；按登记的反序释放
            while (!entries.empty())
            {
                entries.pop_back();
            }

            {
                std::lock_guard<std::mutex> lock(mutex_);
                state_ = state_t::shut_down;
            }
            PLOUTUS_LOGI("{} shutdown end", k_log_tag);
        }

        bool engine_t::is_shut_down() const
        {
            std::lock_guard<std::mutex> lock(mutex_);
            return state_ == state_t::shut_down;
        }

        std::size_t engine_t::size() const
        {
            std::lock_guard<std::mutex> lock(mutex_);
            return entries_.size();
        }
    } // namespace runtime
} // namespace ploutus
