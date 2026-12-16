/*
 * 2026 Hvate
 * All rights reserved.
 *
 * md_replayer_t — 录播行情回放器，实现 sender_i 替代实盘 Md。
 *
 * 回测/离线入口：读取历史 market_data 文件，按 SUB_MKT 订阅队列推送 PUB_MKT。
 * run(steps) 驱动回放步进；与 Ss、bridge 联用见 docs/BACKTEST.md。
 * 回放在调用 run 的线程上同步推送，本类没有自己的线程；shutdown() 让正在跑的 run 在当前 tick 后返回。
 */
#ifndef __PLOUTUS_EXCHANGE_MD_REPLAYER_T__
#define __PLOUTUS_EXCHANGE_MD_REPLAYER_T__

#include "os/fstream.h"
#include "ploutus/protobuf/msg_t.h"
#include "protobuf/market_data_t.pb.h"
#include "protobuf/subscription_t.pb.h"
#include "ploutus/interface/sender_i.h"
#include "ploutus/exchange/md_monitor_t.h"
#include "ploutus/interface/lifecycle_i.h"

#include <queue>
#include <mutex>
#include <atomic>
#include <thread>
#include <vector>
#include <memory>
#include <utility>
#include <boost/filesystem.hpp>

namespace ploutus
{
    namespace exchange
    {
        /*
         * 历史行情 sender：send(SUB_MKT) 入队订阅，run 时按时间序 emit PUB_MKT。
         * 继承 md_monitor_t 做合约/文件切换监控。
         */
        class md_replayer_t : public i::sender_i, public i::lifecycle_i, private md_monitor_t
        {
            public:
                /*
                 * @param files 历史 market_data 文件路径列表，按序回放；file_index_ 从 0 开始。
                 * 构造不读文件，首次 run() 时打开 files_[0]。
                 */
                explicit md_replayer_t(const std::vector<boost::filesystem::path>& files);
                /* 析构时关闭当前 ifs_（若有）。 */
                ~md_replayer_t();
                /* SUB_MKT/UNS_MKT：登记/移除 receptor；不立即读文件。 */
                virtual void send(protobuf::msg_t& msg, std::shared_ptr<i::receptor_i> recptor) override final;
                /* 推进回放；steps=0 表示跑至文件结束。返回本步处理的 tick 数。shutdown 之后直接返回 0。 */
                size_t run(size_t steps = 0);
                /*
                 * 停止回放：正在别的线程上跑的 run 推完当前 tick 后返回，本调用等到它返回为止；
                 * 在回放回调里调用（同一线程）时不等，run 推完当前 tick 后返回。之后的 run 不再推送。
                 */
                void shutdown() override;

            private:
                /* 打开 files_[file_index_] 对应的 ifstream；文件耗尽时返回 nullptr。 */
                std::shared_ptr<os::ifstream> cur_ifs();
                /* 切换到下一个历史文件；file_index_++。 */
                void nxt_ifs();
                /* 处理 subs_/unsubs_ 队列中的 SUB/UNS。 */
                void process_subs();
                /* 读 steps 条 tick 并 PUB_MKT 至各 receptor。 */
                size_t process_marketdata(size_t steps);

            private:
                std::queue<std::pair<protobuf::subscription_t, std::shared_ptr<i::receptor_i>>> subs_;  // 待处理 SUB_MKT 队列
                std::queue<std::shared_ptr<i::receptor_i>> unsubs_;  // 待处理 UNS_MKT receptor 队列
                std::vector<boost::filesystem::path> files_;         // 历史行情文件列表；按序回放
                size_t file_index_;                                  // 当前回放文件下标；nxt_ifs 递增
                std::shared_ptr<os::ifstream> ifs_;                  // 当前打开的文件流；EOF 时切换下一文件
                std::recursive_mutex run_mutex_;                     // run 期间持有；shutdown 借它等 run 返回
                std::atomic<bool> shut_down_{ false };
                std::atomic<std::thread::id> running_thread_{};      // 正在执行 run 的线程
        };
    }
}
#endif
