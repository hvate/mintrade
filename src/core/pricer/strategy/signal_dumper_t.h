/*
 * 2026 Hvate
 * All rights reserved.
 *
 * signal_dumper_t — 因子与行情落盘工具：在 [stime, etime] 内订阅并记录 PUB_SIG/PUB_MKT。
 *
 * 从 signals.conf 解析 contract→signals 映射，connect 后发 SUB_SYM/SUB_SIG；
 * storage_t 持久化 tick 级因子值，print_stat 输出订阅与更新计数。用于因子校验与回测数据准备。
 */
#ifndef __PLOUTUS_PRICER_STRATEGY_SIGNAL_DUMPER_T__
#define __PLOUTUS_PRICER_STRATEGY_SIGNAL_DUMPER_T__

#include "subscriber_t.h"
#include "ploutus/protobuf/msg_t.h"
#include "ploutus/signal/signal_t.h"
#include "ploutus/time/clock_range_t.h"
#include "ploutus/interface/sender_i.h"
#include "ploutus/protobuf/storage_t.h"
#include "types/market_data_t.h"

#include <map>
#include <memory>
#include <vector>

namespace ploutus
{
    namespace pricer
    {
        namespace strategy
        {
            class signal_dumper_t : public ploutus::i::receptor_i, public subscriber_t, public std::enable_shared_from_this<signal_dumper_t>
            {
                public:
                    ~signal_dumper_t(void);
                    signal_dumper_t(const signal_dumper_t&) = delete;
                    signal_dumper_t& operator = (const signal_dumper_t&) = delete;

                    void run();
                    void print_stat();
                    virtual void recv(const ploutus::protobuf::msg_t& msg) override final;

                public:
                    static std::shared_ptr<signal_dumper_t> new_signal_dumper(std::shared_ptr<ploutus::i::sender_i> signal_server, const std::string& stime, const std::string& etime, const std::string& output_filename);

                private:
                    void update_signals();
                    void connect(const std::string& symbol, const std::string& signal);
                    signal_dumper_t(std::shared_ptr<ploutus::i::sender_i> signal_server, const std::string& stime, const std::string& etime, const std::string& output_filename);
                
                private:
                    int count_;                                                        // 全局 tick 计数
                    ploutus::time::clock_range_t clock_range_;                         // [stime, etime] 过滤窗口
                    std::map<std::string, int> contract2count_;                        // 合约 → 已收 tick 计数
                    std::map<std::string, uint64_t> contract2lastupdate_;              // 合约 → 末次 exchange 时间（纳秒）
                    std::shared_ptr<ploutus::protobuf::storage_t> storage_;            // 落盘输出；tick 级因子/行情
                    std::map<std::string, ploutus::signal::signal_t*> signals_;        // 因子名 → ACK 绑定的 signal 指针
                    std::map<std::string, ploutus::types::market_data_t*> contract2md_;       // 合约 → ACK 绑定的行情指针
                    std::map<std::string, std::vector<std::string>> contract2signals_; // 合约 → 订阅因子名列表
            };
        }
    }
}

#endif
        
