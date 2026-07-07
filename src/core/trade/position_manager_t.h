/*
 * 2026 Hvate
 * All rights reserved.
 *
 * position_manager_t — 风控装饰器：持仓上限、净敞口、保证金与开平方向（今/昨仓）校验。
 *
 * 装饰 order_handler_i：pre_place_order 拒单或改写 direction（BUY/SELL/SHORT/COVER）；
 * on_position/on_capital 同步柜台持仓与资金。config 来自 trade_server 配置段。
 */
#ifndef __PLOUTUS_OMS_POSITION_MANAGER_T__
#define __PLOUTUS_OMS_POSITION_MANAGER_T__

#include "order_handler_i.h"

#include <map>
#include <mutex>
#include <memory>
#include <string>
#include <math.h>

namespace ploutus
{
    namespace trade
    {
        /**
        * 风控装饰器：持仓上限、净敞口、保证金与开平方向校验。
        *
        * 装饰 order_handler_i 链；pre_place_order 拒单或改写 direction，
        * on_position/on_capital 同步柜台持仓与 remain_margin。
        */
        class position_manager_t final : public order_handler_i
        {
            public:
                /** trade_server 配置段：保证金、max_size、per-contract 限额等。 */
                struct config_t
                {
                    double remain_margin;                                 // CUSCAP_STS 同步的可用保证金
                    int    default_max_size;                              // 默认单合约最大持仓（手）
                    int    default_max_net_size;                          // 默认单合约最大净敞口（手）
                    std::map<std::string, double> contract2max_net_size;  // 合约 → 净敞口上限
                    std::map<std::string, double> contract2max_size;      // 合约 → 单边持仓上限
                    std::map<std::string, double> contract2margin;        // 合约 → 每手保证金系数
                    std::map<std::string, double> contract2closeOrder;    // 合约 → 平仓挂单限额
                    std::map<std::string, double> contract2max_price;     // 合约 → 涨停价
                    std::map<std::string, double> contract2min_price;     // 合约 → 跌停价
                };

            public:
                static std::shared_ptr<position_manager_t> new_position_manager(bool allow_close_today, const std::shared_ptr<order_handler_i>& handler = std::shared_ptr<order_handler_i>());
                ~position_manager_t(void);
                position_manager_t(const position_manager_t&) = delete;
                position_manager_t& operator = (const position_manager_t&) = delete;

                /** 从配置文件重载 config_t。 */
                void reload_config();

                /** 从 risk.conf 重载 positions_（赋值，conf 为准）。 */
                void reload_position();

                /** 手动调整 remain_margin（测试/对账）。 */
                void reset_margin(long diff);

                /** 运行时更新涨跌停价（如 MD 推送）；覆盖 symbol_list 中的静态值。 */
                void update_price_limits(const std::string& contract, double max_price, double min_price);

                void print_positions(const std::string& contract);

            private:
                position_manager_t(const std::shared_ptr<order_handler_i>& handler, bool allow_close_today);

                /**
                 * 风控拒单或改写 direction（今/昨/开平）；
                 * 更新 buying/shorting 在途量。
                */
                virtual bool pre_place_order(protobuf::place_order_t& order, protobuf::order_result_t& result) override;

                /** 下单失败时 undo processing volume。 */
                virtual bool post_place_order(protobuf::place_order_t& order, protobuf::order_result_t& result, const bool success) override;

                /** 成交/撤单后更新 bought/shorten/selling 等账本。 */
                virtual void pre_on_result(protobuf::order_result_t& result) override;
                virtual void post_on_result(protobuf::order_result_t& result) override;

                /** POS_STS 同步柜台持仓至 positions_；conf 已灌仓时跳过（conf 为准）。 */
                virtual void on_position(const protobuf::query_position_t& pos) override;

                /** CUSCAP_STS 更新 remain_margin。 */
                virtual void on_capital(const protobuf::query_customercapital_t& cap) override;

                bool check_max_size(const std::string& contract, const int64_t volume);
                bool check_price_limit(const std::string& contract, double price) const;
                bool check_margin(const std::string& contract, const int64_t volume, const double price);

                /** 更新 buying/shorting/selling/covering 在途量；is_undo 时回滚。 */
                void add_processing_volume(const std::string& contract, protobuf::place_order_t_direction_t direction, const int64_t volume, const bool is_undo = false);

                /** 根据当前持仓与 allow_close_today_ 决定开平方向（BUY/SELL/SHORT/COVER 等）。 */
                void get_direction(const std::string& contract, const int64_t volume, const double price, const protobuf::place_order_t_direction_t& origin_direction, protobuf::place_order_t_direction_t& direction);

            private:
                /**
                 * BUY   volume>0 open
                 * SELL  volume<0 close
                 * SHORT volume<0 open
                 * COVER volume>0 close
                */
                struct position_t
                {
                    public:
                        position_t()
                         : bought_yesterday{0}, shorten_yesterday{0}, bought{0}, shorten{0}, 
                           buying{0}, shorting{0}, selling_yesterday{0}, covering_yesterday{0}, 
                           selling{0}, covering{0}, max_pos{0}, margin_cost{0}, margin_price{0}, already_open{false}
                        {
                        }

                    public:
                        int64_t bought_yesterday;      // 昨多头持仓（手）
                        int64_t shorten_yesterday;     // 昨空头持仓（手）
                        int64_t bought;                // 今多头已成交持仓
                        int64_t shorten;               // 今空头已成交持仓
                        int64_t buying;                // 买开在途量（pre_place 累加，回报扣减）
                        int64_t shorting;              // 卖开在途量
                        int64_t selling_yesterday;     // 平昨多卖在途量
                        int64_t covering_yesterday;    // 平昨空买在途量
                        int64_t selling;               // 平今多卖在途量
                        int64_t covering;              // 平今空买在途量
                        int64_t max_pos;               // 历史最大单边持仓（风控统计）
                        int64_t margin_cost;           // 占用保证金估算（手×margin_price×系数）
                        double  margin_price;          // 最近用于算保证金的价格
                        bool    already_open;          // 当日是否已有开仓（今/昨平规则用）
                };

            private:
                std::mutex mutex_;
                config_t config_;                              // reload_config 从 trade_server 配置段加载
                bool allow_close_today_;                       // true 允许平今；false 强制平昨
                bool positions_from_conf_{false};              // risk.conf 已灌仓时 POS_STS 不再 +=
                bool capital_from_conf_{false};                // total_margin>0 时 CUSCAP_STS 不再覆盖
                std::map<std::string, position_t> positions_;  // 合约 → 持仓账本；conf 与回报同步
        };
    }
}

#endif
