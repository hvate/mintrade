# trade：每账户一个交易核心

`trade_server_t`（Ts）一个账户一个，所有状态只在它的工作线程上改。架构上的位置见 [docs/ARCHITECTURE.md](../../../docs/ARCHITECTURE.md)，行为见 [docs/TRADE_SERVER.md](../../../docs/TRADE_SERVER.md)。

| 子目录 | 文件 | 内容 |
|--------|------|------|
| [`server/`](server/) | `trade_server_t.h`、`trade_server_internal.h` | Ts 对外接口、账户状态视图 `account_state_t`；各实现文件共用的内部定义（单号分配、柜台回报接收方） |
| | `trade_server_t.cpp` | 构造、下单撤单、回报处理、准入（规则链 → 柜台连接 → 账户关卡）、配置重载 |
| | `trade_server_snapshot.cpp` | 启动持仓 / 资金 / 挂单快照，盘中资金对账、持仓对账（Reconciliation）与告警，`account_state()` |
| | `trade_server_recovery.cpp` | 订单流水按交易日打开 / 滚动，重启后接管上一次的在途单（Recovery） |
| | `trade_server_reconcile.cpp` | 发单结果未知、终态回报对不上账本的订单：逐笔向柜台查单核对，人工结单 |
| | `trade_server_split.cpp` | 反手拆单的下单、撤单、父单回报合成 |
| | `trade_server_guard.cpp` | 停止 / 恢复交易、撤全部挂单，告警出口（`set_alert_source` / `alert`） |
| | `trade_server_session.cpp` | 柜台连接状态：断线时拒新单，重新登录后逐笔查挂单、再查资金 |
| [`ledger/`](ledger/) | `order_ledger_t.*` | 唯一权威账本（门面，一把锁）：在途单、单号映射、外部挂单、限额 |
| | `position_book_t.*` | 持仓：各合约多空今昨、在途开平、按策略持仓、柜台快照、盘中持仓对账 |
| | `margin_book_t.*` | 保证金：预算、保证金率、成交保证金、资金快照与资金对账 |
| | `order_types_t.*` | 账本、规则链、拆单共用的类型（持仓快照、账本视图、准入判定、拆单腿、自成交视图） |
| [`risk/`](risk/) | `risk_config_t.*` | `risk.conf` 解析结果（注入给账本和规则链，不读全局配置） |
| | `order_rules_t.*` | 准入规则链：价格限制 → 开平方向和可平量 → 持仓上限 → 保证金 → 自成交 |
| | `account_guard_t.*` | 账户级关卡：报撤单笔数、当日亏损熔断、停止交易 |
| [`order/`](order/) | `order_manager_t.*` | Ts 侧订单生命周期表：在管订单、拆单父单、发送结果未知的请求、待核对订单与查单轮询（只管状态，工作线程上用） |
| | `order_router_t.*` | 按单登记的回报路由（`local_id → receptor`） |
| | `order_journal_t.*` | 订单流水读写（重启接管用） |
| | `split_order_t.*` | 反手单拆成平仓段 + 开仓段、合成父单回报 |
| [`self_trade/`](self_trade/) | `self_trader_t.*` | 本地撮合层：策略单先在本地按中间价撮合，剩余的再转发 Ts（不经 Ts 风控） |

对外头文件经 `include/ploutus/trade` 链接发布，写 `#include <ploutus/trade/server/trade_server_t.h>` 这种带子目录的路径。子目录之间互相引用也用这种写法，同一子目录内直接写文件名。
