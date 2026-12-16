/*
 * 2026 Hvate
 * All rights reserved.
 *
 * md_monitor_t 实现 — 线程安全的 register/unregister/find_receptors。
 */

#include <algorithm>
#include "md_monitor_t.h"

using ploutus::i::receptor_i;
using namespace ploutus::exchange;

void md_monitor_t::register_receptor(const std::string& instr, const std::shared_ptr<receptor_i>& receptor)
{
    std::unique_lock<std::mutex> lock(mutex_);
    instr2receptors_[instr].push_back(receptor);
}

void md_monitor_t::unregister_receptor(const std::shared_ptr<i::receptor_i>& receptor, std::set<std::string>& unused_contracts)
{
    std::unique_lock<std::mutex> lock(mutex_);
    for (auto& pair : instr2receptors_)
    {
        auto& contract = pair.first;
        auto& receptors = pair.second;
        receptors.erase(std::remove(receptors.begin(), receptors.end(), receptor), receptors.end());
        if (receptors.empty()) unused_contracts.insert(contract);
    }

    for (auto& instr : unused_contracts)
    {
        instr2receptors_.erase(instr);
    }
}

std::vector<std::shared_ptr<receptor_i>> md_monitor_t::find_receptors(const std::string& instr)
{
    // 只查不插：没人订的合约（组播行情什么都推、退订后还在路上的 tick）不能留下空条目，
    // 否则下一次 unregister_receptor 会把它们当成「已无订阅者」交给上层去退订
    std::unique_lock<std::mutex> lock(mutex_);
    auto it = instr2receptors_.find(instr);
    if (it == instr2receptors_.end())
    {
        return {};
    }
    return it->second;
}

bool md_monitor_t::empty()
{
    std::unique_lock<std::mutex> lock(mutex_);
    return instr2receptors_.empty();
}
