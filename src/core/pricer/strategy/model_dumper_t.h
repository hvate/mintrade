/*
 * 2026 Hvate
 * All rights reserved.
 *
 * model_dumper_t — 离线模型训练数据导出：按 strategy_info.conf 订阅多合约行情与因子，写入 storage 文件。
 *
 * 继承 subscriber_t，在交易时段内将 PUB_MKT/PUB_SIG 快照序列化到 protobuf storage；
 * run() 阻塞至 clock_range_ 结束。用于回归模型特征落盘，不参与实盘交易。
 */
#ifndef __PLOUTUS_PRICER_STRATEGY_MODEL_DUMPER_T__
#define __PLOUTUS_PRICER_STRATEGY_MODEL_DUMPER_T__

#include "subscriber_t.h"
#include "market_stat_t.h"
#include "ploutus/protobuf/msg_t.h"
#include "ploutus/signal/signal_t.h"
#include "ploutus/interface/sender_i.h"
#include "ploutus/protobuf/storage_t.h"
#include "ploutus/time/clock_range_t.h"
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
            /* 按模型名聚合 signal_stat_t / market_stat_t，定时写入输出文件。 */
            class model_dumper_t : public ploutus::i::receptor_i, public subscriber_t, public std::enable_shared_from_this<model_dumper_t>
            {

                public:
                    ~model_dumper_t(void);
                    model_dumper_t(const model_dumper_t&) = delete;
                    model_dumper_t& operator = (const model_dumper_t&) = delete;

                    void run();
                    virtual void recv(const ploutus::protobuf::msg_t& msg) override final;

                public:
                    static std::shared_ptr<model_dumper_t> new_model_dumper(std::shared_ptr<ploutus::i::sender_i> signal_server, const std::string& output_filename);

                private:
                    void update_md(const std::string& model);
                    void update_signals(const std::string& model);
                    void copy_signal(signal_stat_t& from, signal_stat_t& to);

                private:
                    model_dumper_t(std::shared_ptr<ploutus::i::sender_i> signal_server, const std::string& output_filename);

                private:
                    std::map<std::string, bool> model2type_;                 // 模型名 → 是否 delta 类型
                    std::map<std::string, double> model2ticksize_;           // 模型 → 合约 tick
                    std::map<std::string, std::string> model2contract_;      // 模型 → trade_symbol
                    std::shared_ptr<ploutus::protobuf::storage_t> storage_;  // 模型特征落盘输出
                    std::map<std::string, ploutus::signal::signal_t*> signals_;      // 因子名 → 绑定指针
                    std::map<std::string, ploutus::types::market_data_t*> model2md_;     // 模型 → 行情指针
                    std::map<std::string, std::vector<std::string>> model2signals_;  // 模型 → 依赖因子名
                    std::map<std::string, std::map<std::string, double>> coeffmap_;  // 模型 → 因子系数表

                    ploutus::time::clock_range_t clock_range_;               // 录制时间窗口
                    std::map<std::string, signal_stat_t> last_signals_;      // 模型 → 上一 tick 因子统计
                    std::map<std::string, signal_stat_t> cmpl_signals_;      // 模型 → 当前完整因子统计
            };
        }
    }
}

#endif
        
