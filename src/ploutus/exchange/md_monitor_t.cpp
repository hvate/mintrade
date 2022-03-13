/*
 * Copyrights (c) 2014 Zhenyu Wu
 * All rights reserved.
 */
#include "md_monitor_t.h"
#include "src/ploutus/protobuf/msg_t.h"

#include <map>
#include <algorithm>

using namespace ploutus::exchange;
using ploutus::i::receptor_i;
using ploutus::protobuf::msg_t;
using ploutus::protobuf::market_data_t;

void md_monitor_t::register_receptor(const std::string& instr, const std::shared_ptr<receptor_i>& recptor)
{
    std::unique_lock<std::mutex> lock(mutex_);
    instr2receptors_[instr].push_back(recptor);
}

void md_monitor_t::unregister_receptor(const std::shared_ptr<i::receptor_i>& receptor, std::set<std::string>& unused_contracts)
{
    std::unique_lock<std::mutex> lock(mutex_);
    for (auto & pair : instr2receptors_)
    {
        auto & contract = pair.first;
        auto & receptors = pair.second;
        receptors.erase(remove(receptors.begin(), receptors.end(), receptor), receptors.end());
        if (receptors.empty())
        {
            unused_contracts.insert(contract);
        }
    }

    for (auto & instr : unused_contracts)
    {
        instr2receptors_.erase(instr);
    }
}

std::vector<std::shared_ptr<receptor_i>> md_monitor_t::find_receptors(const std::string& instr)
{
    std::unique_lock<std::mutex> lock(mutex_);
    return instr2receptors_[instr];
}

bool md_monitor_t::empty()
{
    return instr2receptors_.empty();
}
