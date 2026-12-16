# 系统架构（实盘交易链路）

> **权威范围**：进程级架构——各组件对应的类、线程、队列和事件顺序保证。各组件的细节以专篇为准：Ts 见 [TRADE_SERVER.md](TRADE_SERVER.md)，全链路业务阶段见 [E2E_PIPELINE.md](E2E_PIPELINE.md)，因子到下单见 [SIGNAL_TO_ORDER.md](SIGNAL_TO_ORDER.md)。

**原则：一个账户，一个交易核心，一个状态写入线程；账户之间并行，账户内部的事件按确定的顺序处理。**

---

## 总图

```mermaid
flowchart LR
    MdA["行情适配器\nCTP Md（md_exchange_imp_t）\n多路主备 md_merger_t"]
    MdE["MarketData Engine\nSPSC 分发池 + md_cacher_t"]
    SigE["Signal Engine\nsignal_server_t"]
    StrE["Strategy Engine\nstrategy_engine_t\n每个策略一个事件线程"]
    CmdQ[["交易命令队列\nactor_t mailbox"]]
    RptQ[["策略回报队列\nstrategy_engine_t 回报口"]]
    Mon["监控与告警\nmonitor::alert_center_t"]
    Broker[("CTP / 其他柜台")]

    subgraph Core["账户交易核心 · 单线程（trade_server_t 工作线程，每个账户一个）"]
        TS["Trade Server\ntrade_server_t"]
        Risk["Risk Engine\nrule_chain_t + account_guard_t"]
        OM["Order Manager\norder_manager_t + order_ledger_t + order_router_t"]
        Recon["Reconciliation\n查单核对 + 资金 / 持仓对账"]
        AS["Account State\naccount_state_t"]
        RM["Recovery Manager\n重启接管旧单"]
        OJ["Order Journal\norder_journal_t"]
        PM["Position Manager\nposition_book_t"]
        MM["Margin Manager\nmargin_book_t"]
        GW["Trading Gateway\nCTP Td（td_exchange_imp_t）"]
    end

    MdA --> MdE --> SigE --> StrE
    StrE --> CmdQ --> TS
    TS --> Risk --> OM --> GW
    OM --> PM
    OM --> MM
    Recon --> AS
    RM --> OJ
    GW <--> Broker
    OM --> RptQ --> StrE
    GW --> Mon
    TS --> Mon
```

---

## 组件对照

| 图中组件 | 代码 | 运行线程 | 说明 |
|----------|------|----------|------|
| 行情适配器 | CTP Md（[`md_exchange_imp_t.h`](../src/core/exchange/ftdc/md_exchange_imp_t.h)）；多路主备 [`md_merger_t`](../src/core/exchange/md_merger_t.h) | CTP 行情回调线程 | 登录、订阅、断线重订阅；主备见 [MD_FAILOVER.md](MD_FAILOVER.md) |
| MarketData Engine | FTDC 行情模板里的 SPSC 分发池（[`spsc_dispatch_pool.h`](../src/core/utils/spsc_dispatch_pool.h)）+ Ss 的 `md_cacher_t` | 分发 worker 线程（按合约固定） | 同一合约的 tick 始终在同一个 worker 上，保序；`market_data_t` 用 seqlock 写，读方不撕裂 |
| Signal Engine | [`signal_server_t`](../src/core/signal/signal_server_t.h) | 分发 worker / Ss 自己的线程 | 因子计算，`PUB_SIG` 只是通知，值从 `signal_t::snapshot()` 取 |
| Strategy Engine | [`strategy_engine_t`](../src/core/pricer/strategy/strategy_engine_t.h) + `regression_t` | 每个策略一个事件线程（`st:<策略名>`） | 行情、信号、回报、任务在同一个线程上按入队顺序处理，见 [§策略事件线程](#策略事件线程) |
| 交易命令队列 | Ts 的 [`runtime::actor_t`](../src/core/runtime/actor_t.h) mailbox | 投递方：策略线程、柜台回调线程 | 双缓冲批处理，见 [§交易命令队列](#交易命令队列) |
| Trade Server | [`trade_server_t`](../src/core/trade/server/trade_server_t.h) | Ts 工作线程（每个账户一个） | 下单 / 撤单 / 回报 / 查询的编排 |
| Risk Engine | [`rule_chain_t`](../src/core/trade/risk/order_rules_t.h)（价格、开平、持仓上限、保证金、自成交）+ [`account_guard_t`](../src/core/trade/risk/account_guard_t.h)（笔数、亏损熔断、停止交易） | Ts 工作线程 | 准入顺序：规则链 → 柜台已登录 → 账户关卡 |
| Order Manager | [`order_manager_t`](../src/core/trade/order/order_manager_t.h)（Ts 侧订单生命周期：在管订单、撤单挂起、发送结果未知 / 待核对的订单）+ [`order_ledger_t`](../src/core/trade/ledger/order_ledger_t.h)（在途订单、单号映射、外部挂单簿、限额）+ [`order_router_t`](../src/core/trade/order/order_router_t.h)（回报路由）+ [`split_order_t`](../src/core/trade/order/split_order_t.h)（反手拆单） | Ts 工作线程 | 一笔回报的校验、落仓、算保证金在账本的同一次加锁里完成 |
| Position Manager | [`position_book_t`](../src/core/trade/ledger/position_book_t.h) | Ts 工作线程（账本锁内） | 今昨仓、在途开平、策略持仓、柜台持仓汇总、盘中持仓对账 |
| Margin Manager | [`margin_book_t`](../src/core/trade/ledger/margin_book_t.h) | Ts 工作线程（账本锁内） | 预算、保证金率、占用计算、资金快照、盘中资金对账 |
| Reconciliation | [`trade_server_reconcile.cpp`](../src/core/trade/server/trade_server_reconcile.cpp)（发送结果未知、终态回报对不上的订单逐笔查单）+ [`trade_server_snapshot.cpp`](../src/core/trade/server/trade_server_snapshot.cpp)（`capital_check_seconds` 资金对账、`position_check_seconds` 持仓对账） | Ts 工作线程（命名定时任务） | 对不上时报告警，不改账本 |
| Account State | [`account_state_t`](../src/core/trade/server/trade_server_t.h)，`trade_server_t::account_state()` | 在 Ts 工作线程上取齐，返回副本 | 柜台连接、交易日、停止交易、保证金、持仓、在途 / 待核对订单、对账告警状态 |
| Recovery Manager | [`trade_server_recovery.cpp`](../src/core/trade/server/trade_server_recovery.cpp) | Ts 工作线程 | 读回流水续编单号，挂单快照核对后接管旧单，策略按名字认领 |
| Order Journal | [`order_journal_t`](../src/core/trade/order/order_journal_t.h) | Ts 工作线程 | 每个账户每个 CTP 交易日一个文件，换交易日自动换文件 |
| Trading Gateway | CTP Td（[`td_exchange_imp_t.h`](../src/core/exchange/ftdc/td_exchange_imp_t.h) + [`src/adapters/ctp`](../src/adapters/ctp/td_exchange_t.h)） | 发送：Ts 工作线程；回调：CTP 交易回调线程 | 回调只把回报拷贝后投进 Ts 的命令队列 |
| 监控与告警 | [`monitor::alert_center_t`](../src/core/monitor/alert_center_t.h) | 报告方的线程（同步） | 节流、日志 / JSONL 出口，见 [src/core/monitor/README.md](../src/core/monitor/README.md) |
| 策略回报队列 | `strategy_engine_t::report_port()`（`order_handler_t::use_strategy_engine` 登记给 Ts） | Ts 工作线程入队，策略线程出队 | Ts 只入队不等策略，慢策略不拖住交易核心 |

---

## 线程与队列

| 线程 | 个数 | 做什么 | 入口队列 |
|------|------|--------|----------|
| CTP 行情回调 | 每个行情前置一个 | 收 tick，按合约投进 SPSC 分发队列 | — |
| 行情分发 worker | `md_dispatch_options_t` 配置（默认按核数） | 写 `market_data_t`、算因子、通知订阅方（策略事件线程入队） | 每个 worker 一个 SPSC 队列 |
| 策略事件线程 `st:<策略名>` | 每个策略一个 | 处理行情 / 信号 / 回报 / 任务，下单投进 Ts 命令队列 | Disruptor 多生产者环形队列（默认 4096 槽） |
| Ts 工作线程 | 每个账户一个 | 准入、记账、发柜台、处理回报、对账、定时任务 | `actor_t` mailbox（双缓冲） |
| CTP 交易回调 | 每个账户一个 | 回报、查询应答拷贝后投进 Ts mailbox | — |

告警不单独起线程：低频事件，在报告方线程上同步写日志 / 文件（只在状态变化时报，不在每笔单或每个 tick 上报）。

---

## 事件顺序保证

- **账户内**：命令（下单、撤单、查询、配置）、柜台回报和定时任务都在该账户的 Ts 工作线程上串行执行，按进 mailbox 的先后（全局 FIFO；同一线程投递的保持先后）。到期的定时任务排在当前这一批命令前面。所以账户状态只有一个写入者，不需要业务锁。
- **策略内**：行情、信号、回报和策略自己投的任务都在策略事件线程上串行，按入队时取到槽位的先后。行情和信号值在**入队时**拷贝成快照，策略处理时看到的是那一刻的值，不会被后面的 tick 改掉。
- **策略 ↔ Ts**：策略下单只是往 Ts mailbox 投一条命令；Ts 回报只是往策略队列放一条事件。两边互不等待（策略队列满时 Ts 才会等，并报告警 `strategy_queue_full`）。
- **账户之间**：各账户的 Ts、Td 是独立的对象和线程，互不加锁，可以并行。行情和信号由所有账户共享，只读。

---

## 策略事件线程

[`strategy_engine_t`](../src/core/pricer/strategy/strategy_engine_t.h) 给每个策略一个事件线程，取代原来「行情在 Ss 线程上、回报在 Ts 线程上，靠策略锁串行」的做法。

- 队列：[Disruptor-cpp](../thirdparty/disruptor-cpp/PLOUTUS.md) 多生产者 `RingBuffer`，槽位预先分配。生产者 `tryNext` 抢槽、原地填好、`publish`；消费者一次处理一批，处理完写一次消费序号。
- 入队即快照：`PUB_MKT` 把 `market_data_t` 拷成 `market_snapshot_t`；`PUB_SIG` 把本策略订阅的信号值拷下来；`ORD_STS` / `TD_SESSION` 用 `CopyFrom` 拷进槽里（复用容量，不再分配）。
- 等待方式（`PLOUTUS_STRATEGY_WAIT`）：`blocking`（默认，消费者睡着时才唤醒，几乎不占 CPU）、`phased`（先自旋 50µs、再让出 500µs，再睡）、`yielding`、`busy_spin`（独占一个核，延迟最低）。可用 `PLOUTUS_STRATEGY_CPU` 绑核。
- 队列满：非事件线程的生产者让出 CPU 等空位，ERROR 日志按第 1、2、4、8… 次打并报告警；事件线程自己投的事件就地处理。
- 关停：`regression_t::shutdown()` 先停事件线程（丢掉没处理的事件），再关策略。
- 关掉（`PLOUTUS_STRATEGY_THREAD=0`）时回到原来的直接调用方式，行为和以前一样。

为什么不用 `moodycamel::ConcurrentQueue`：它只保证同一生产者内的先后，`ACK_MKT`（订阅线程）和第一条 `PUB_MKT`（行情线程）来自不同线程，可能乱序而丢掉第一笔 tick；另外 protobuf 2.6 的消息没有移动构造，进出队列都是拷贝加分配。Disruptor 按抢槽顺序全局有序、槽位原地填，两点都满足。

---

## 交易命令队列

Ts 的命令队列是 [`runtime::actor_t`](../src/core/runtime/actor_t.h) 的 mailbox：

- 两个 `vector` 双缓冲：投递方持锁 `push_back`；工作线程一次加锁把整批换出来，放锁后逐个执行。容量留给下一轮，稳态下队列本身不分配内存。
- 只在工作线程睡着时唤醒它（`notify_one`），工作线程忙时投递不发 futex。
- `wait_idle()` 用单独的条件变量，不和工作线程的唤醒混在一起。
- 命名定时任务（持仓快照重查、资金 / 持仓对账、待核对查单、延迟下单）到期后排在这一批命令前面执行。

队列里的元素仍是 `std::function`：捕获的下单请求（`place_order_t` 拷贝）会分配一次，这是 protobuf 消息拷贝本身的开销。

---

## 对账与告警

| 对账 | 频率 | 比什么 | 对不上时 |
|------|------|--------|----------|
| 发送结果未知 / 终态回报对不上 | 每 3 秒查一笔 | 柜台的订单状态 vs 账本 | 告警 `request_outcome_unknown` / `order_report_inconsistent`；约 1 分钟还没对上报 `order_unresolved`（critical） |
| 资金 | `capital_check_seconds` | 保证金占用、本地余量 vs 柜台 | 连续两次超差报 `margin_mismatch` / `headroom_shortfall`，恢复报 `_cleared` |
| 持仓 | `position_check_seconds` | 每个合约多头、空头手数 vs 柜台 | 连续两次对不上报 `position_mismatch`（critical），恢复报 `position_mismatch_cleared` |
| 重启接管 | 启动时 | 流水里没完结的订单 vs 柜台挂单 | `recovery_mismatch`（critical） |

全部告警码、级别和出口见 [src/core/monitor/README.md](../src/core/monitor/README.md)。

---

## 运行开关（实盘入口）

| 开关 | 位置 | 作用 |
|------|------|------|
| `PLOUTUS_STRATEGY_THREAD` | 环境变量 | 策略事件线程，默认 1 开 |
| `PLOUTUS_STRATEGY_WAIT` | 环境变量 | 事件线程等待方式，默认 `blocking` |
| `PLOUTUS_STRATEGY_CPU` | 环境变量 | 第一个策略事件线程绑的核，后面的策略依次加 1 |
| `PLOUTUS_ALERT_FILE` | 环境变量 | 告警另外追加到这个 JSONL 文件 |
| `capital_check_seconds` / `position_check_seconds` | `risk.conf` | 盘中资金 / 持仓对账间隔，0 不查 |

入口：[`demo_ctp_live.cpp`](../src/examples/cpp/live/demo_ctp_live.cpp)（多账户实盘）、[`demo_live_trading_system.cpp`](../src/examples/cpp/live/demo_live_trading_system.cpp)（录播行情 + 仿真 Td 的同一条链路）。

---

## 相关文档

| 主题 | 文档 |
|------|------|
| Trade Server 细节 | [TRADE_SERVER.md](TRADE_SERVER.md) |
| 全链路业务阶段 | [E2E_PIPELINE.md](E2E_PIPELINE.md) |
| 因子 → 下单 | [SIGNAL_TO_ORDER.md](SIGNAL_TO_ORDER.md) |
| 策略层 | [src/core/pricer/strategy/README.md](../src/core/pricer/strategy/README.md) |
| 监控与告警 | [src/core/monitor/README.md](../src/core/monitor/README.md) |
| 运行时（actor / engine） | [src/core/runtime/README.md](../src/core/runtime/README.md) |
| 行情主备 | [MD_FAILOVER.md](MD_FAILOVER.md) |
| 配置 | [CONFIG.md](CONFIG.md) |
