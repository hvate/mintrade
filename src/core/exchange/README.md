# 交易所接入层（`src/core/exchange/`）

**Exchange 层**提供行情与交易的 **core 侧实现**：订阅登记表、多路行情主备合并，以及接近 CTP FTDC 语义的 **SPI 模板**。录播回放和仿真撮合（`md_replayer_t`、`td_sim_i` 及其子类、`td_rander_t`）只用于回测和联调，代码在 [`src/core/backtest/exchange/`](../backtest/exchange/)；它们的命名空间仍是 `ploutus::exchange`，消息流和本目录的实盘组件一样，所以继续在本文件里说明。与具体厂商 SDK 解耦——**连柜台**的薄包装在 `src/adapters/<vendor>/` 的 `md_exchange_t` / `td_exchange_t` 中，通常私有继承 `exchange/ftdc/*_imp_t` 并转发 `sender_i::send`。

| 使用场景 | 典型入口 | 类型（所在目录） |
|----------|----------|------------------|
| 实盘 / 联调 | `mkt.Md(type=…)`、`mkt.Td(type=…)` | 适配器包装 `ftdc/*_imp_t`（见 [ADAPTERS.md](../../../docs/ADAPTERS.md)） |
| 录播 / 路径 A | `mkt.MdReplayer([*.new])`、`run_factor_replay.py` | **`md_replayer_t`**（`backtest/exchange/`） |
| 带因子回测 / bridge | `simulator.TdMarket` / `TdPats` + `RegressionFast` | **`td_sim_i`** 子类（`backtest/exchange/`） |
| Ts 拒单压测 | `mkt.TdRander(pass_rate=…, reject_rate=…)` + `mkt.Ts` | **`td_rander_t`**（`backtest/exchange/`；非 bridge 撮合） |
| 手工控制台下单 | C++ `td_console_t::new_console` | 在 [`core/tools/`](../tools/)（`ploutus::console`） |

统一消息模型：`protobuf::msg_t` + `sender_i::send` / `receptor_i::recv`，详见 [SENDER_RECEPTOR.md](../../../docs/SENDER_RECEPTOR.md)。全链路七阶段见 [E2E_PIPELINE.md](../../../docs/E2E_PIPELINE.md)；回测路径 A/B 见 [BACKTEST.md](../../../docs/BACKTEST.md) 与 [bridge/README.md](../backtest/bridge/README.md)。

命名空间：`ploutus::exchange`。头文件通过 [`include/ploutus/exchange/`](../../../include/ploutus/exchange/) symlink 发布（`bash scripts/create-include-symlinks.sh`）；录播与仿真 Td 的头文件在 `ploutus/backtest/exchange/`。

---

## 1. 在整体架构中的位置

Ploutus 把 **Md（行情 sender）** 与 **Td（交易 sender）** 抽象为同一套 `msg_t` 协议。Exchange 层负责「把 tick / 柜台回报变成 `PUB_MKT` / `ORD_STS`」，上层 Signal Server、Trade Server、策略只依赖接口，不依赖 CTP 头文件。

```
src/adapters/<vendor>/
    md_exchange_t / td_exchange_t   ← 薄包装，实现 sender_i
        ↓ 私有继承
src/core/exchange/ftdc/
    md_exchange_imp_t / td_exchange_imp_t   ← FTDC SPI 模板（登录、订阅、回调转 protobuf）

src/core/exchange/（本目录，实盘侧，无厂商 SDK）
    md_monitor_t           ← 合约 → receptor 登记表
    md_merger_t            ← 多路行情主备合并：先到先用、去重保序（见 docs/MD_FAILOVER.md）

src/core/backtest/exchange/（回测 / 联调用，命名空间同为 ploutus::exchange）
    md_replayer_t          ← 离线 Md，替代实盘
    td_sim_i + td_market_t / td_pats_t   ← bridge 仿真 Td
    td_rander_t            ← 随机回报；可订阅行情按盘口撮合（压测、单遍回放）
```

```mermaid
flowchart TB
    subgraph Adapters["src/adapters/（连柜台）"]
        CtpMd["ctp::md_exchange_t"]
        CtpTd["ctp::td_exchange_t"]
    end

    subgraph CoreEx["src/core/exchange/"]
        FtdcMd["ftdc::md_exchange_imp_t"]
        FtdcTd["ftdc::td_exchange_imp_t"]
        Monitor["md_monitor_t"]
    end

    subgraph BtEx["src/core/backtest/exchange/"]
        Replay["md_replayer_t"]
        SimTd["td_sim_i → td_market_t / td_pats_t"]
    end

    subgraph Upper["上层服务"]
        Ss["signal_server_t"]
        Ts["trade_server_t"]
        Bridge["bridge + regression_t"]
    end

    CtpMd --> FtdcMd
    CtpTd --> FtdcTd
    FtdcMd --> Monitor
    Replay --> Monitor

    Monitor -->|"PUB_MKT"| Ss
    Monitor -->|"PUB_MKT"| Bridge
    Ss -->|"SUB_MKT"| CtpMd
    Ss -->|"SUB_MKT"| Replay

    Ts -->|"PLC_ORD / ABT_ORD"| CtpTd
    Ts -->|"PLC_ORD"| SimTd
    SimTd -->|"SUB_SYM → PUB_MKT"| Replay
    CtpTd -->|"ORD_STS"| Ts
    SimTd -->|"ORD_STS"| Ts
```

| 对比 | `src/core/exchange/` + `src/core/backtest/exchange/` | `src/adapters/<vendor>/` |
|------|------------------------|---------------------------|
| 职责 | 协议无关逻辑、FTDC 通用 SPI；录播、仿真在 `backtest/exchange/` | 绑定厂商 API、编译进 `libctp.a` 等 |
| 依赖 | 仅 core + protobuf | 厂商 SDK 头文件 / `.so` |
| Python | `MdReplayer`、`TdMarket`、`TdPats`、`TdRander` | `mkt.Md`、`mkt.Td`（type 0 起，见 ADAPTERS） |
| 构建 | `md_monitor_t` 编入 **`ploutus_core`**，`md_merger_t` 编入 **`ploutus_live`**，`backtest/exchange/` 编入 **`ploutus_backtest`** | `PLOUTUS_BUILD_*`（除 CTP 外默认 OFF），链 `ploutus_live`，链入 `libc_mod.so` |

适配器能力矩阵与 Python `type` 编号见 [ADAPTERS.md](../../../docs/ADAPTERS.md)（**勿在本文件重复厂商表**）。

---

## 2. 目录与文件

```
src/core/exchange/
├── md_monitor_t.*        # 合约订阅登记表（instr → receptors）
├── md_merger_t.*         # 多路行情主备合并
└── ftdc/
    ├── md_exchange_imp_t.h   # FTDC 行情 SPI 模板（header-only）
    └── td_exchange_imp_t.h   # FTDC 交易 SPI 模板（header-only）

src/core/backtest/exchange/
├── md_replayer_t.*       # 录播 Md：SUB_MKT → PUB_MKT
├── td_sim_i.*            # 仿真 Td 抽象：SUB_SYM、统计、process_orders 钩子
├── td_market_t.*         # 即时全成 + slippage（回测默认）
├── td_pats_t.*           # PATS 风格撮合（细粒度排队模型）
└── td_rander_t.*         # 随机拒单/撤单；订阅行情后按盘口撮合（Ts 压测、单遍回放）
```

| 录播格式 | 使用方 | 说明 |
|----------|--------|------|
| **4 字节小端长度 + `market_data_t` protobuf** | `md_replayer_t`、`MdReplayer` | 与 `TickDumper` / CI 小样一致；见 [CI_REPLAY.md](../../../docs/CI_REPLAY.md) |
| 同上，多文件按序 | `md_replayer_t(files[])` | `file_index_` 递增切换；`run(steps)` 驱动 |

---

## 3. 核心类型

| 类 | 继承 / 形态 | 职责 |
|----|-------------|------|
| `md_monitor_t` | 独立类 | 维护 `instr → vector<receptor_i>`；`register_receptor` / `unregister_receptor`；退订时输出 `unused_contracts` 供上层 `UNS_SYM` |
| `md_replayer_t` | `public sender_i`, `private md_monitor_t` | 读 `*.new` 按序 `PUB_MKT`；`send(SUB_MKT/UNS_MKT)` 入队，`run()` 批量 ACK 并回放 |
| `td_sim_i` | `sender_i` + `receptor_i` | 仿真柜台基类：`subscribe` 向 Md 发 **`SUB_SYM`**；子类实现 `send(PLC_ORD)`、`recv(PUB_MKT)`、`process_orders()`；汇总拒单/成交统计 |
| `td_market_t` | `public td_sim_i` | tick 末 **process_orders** 即时全成；成交价 = 限价 ± **slippage（tick）**；不读 bid/ask、不区分 IOC/GFD；回报 NEW → ACCEPT → FILLED |
| `td_pats_t` | `public td_sim_i` | PATS 语义：原生 `types::market_data_t` 缓存、本地 `local_id` 分配；适合替换 `td_market_t` 做更细撮合实验 |
| `td_rander_t` | `public sender_i`, `public receptor_i` | 收到 `PLC_ORD` 后同步合成 `ORD_STS` 链：NEW → ACCEPT → FILLED / CANCEL / 挂着，或 NEW → REJECT。每单抽一次 u：`u < reject_` 拒单（默认 0，即不拒单），否则 `u >= pass_` 撤单，其余放行；拒单整单作撤、累计量自洽。放行的单：没有该合约行情时按委托价全部成交；`watch_market(md, contract)` 订阅之后按买一卖一撮合（见下）。**不**用于 bridge 回测 |
| `ftdc::md_exchange_imp_t<…>` | SPI + 线程池 + `md_monitor_t` | CTP 风格 Md：登录、`SubscribeMarketData`、深度回调 → `market_data_t` → `PUB_MKT` |
| `ftdc::td_exchange_imp_t<…>` | SPI | CTP 风格 Td：`PLC_ORD` → `ReqOrderInsert`；`OnRtnOrder/Trade` → `ORD_STS`；查询 → `QUE_ORD` 各类 `*_STS` |

### 3.1 仿真 Td 选型（`td_sim_i` 子类）

| | `td_market_t` | `td_pats_t` | `td_rander_t` |
|--|---------------|-------------|---------------|
| 行情依赖 | 是（`SUB_SYM` + 每 tick `process_orders`） | 是 | 可选（`watch_market` 后按盘口撮合） |
| 撮合模型 | tick 末即时全成 + slippage | PATS 排队/成交 | 无行情：即时按委托价成交；有行情：按买一卖一撮合 |
| bridge 回测 | **推荐默认**（`TdMarket(slippage)`） | 可选（`demo_bridge_marketdata`） | **勿用**（见 BACKTEST 说明） |
| Python | `simulator.TdMarket(md, slippage)` | `simulator.TdPats(md)` | `mkt.TdRander(seed, pass_rate, reject_rate)` |

`td_rander_t` 用于 **Trade Server + 策略** 联调时模拟拒单/撤单路径，以及 `demo_historical_tick_replay` 单遍回放；拒单概率为构造参数 `td_rander_t(seed, pass, reject)`，Python 为 `mkt.TdRander(seed, pass_rate, reject_rate)`。

`watch_market(md, contract)` 之后，放行的单按该合约最新买一卖一撮合：

- 买价 ≥ 卖一（卖价 ≤ 买一）且对手侧有量：立即按对手价全部成交；市价单只要对手侧有量就按对手价成交
- 不穿价的 GFD 挂着，后续 tick 卖一降到买价（买一升到卖价）时按委托价全部成交；挂在涨跌停价上的止盈单因此不会成交
- 不穿价的 IOC、对手侧没量的市价单撤单
- `ABT_ORD` 撤挂着的单；已成交、已撤的单不回
- 不模拟部分成交和排队；成交回报同时填 `price` 和 `avg_filled_px`（策略按后者记 IOC 成交）

挂单成交的回报在行情线程上发出（Ts 收回报会投递到自己的工作线程）。Python 的 `mkt.TdRander` 没有绑定 `watch_market`，仍是发单即成交。`mkt.Ts` 构造时对 `TdRander` **跳过** `init_query`（无真实持仓查询）。

---

## 4. 消息与事件流

类型码分区见 [`protobuf/msg_t.h`](../protobuf/msg_t.h) 与 [PROTOBUF.md](../../../docs/PROTOBUF.md)。本目录直接涉及 **Md 区间 `0x000x`** 与 **Td 区间 `0x100x`**。

### 4.1 行情：`SUB_MKT` → `PUB_MKT`

**实盘 / FTDC 模板**（`md_exchange_imp_t`）：

```mermaid
sequenceDiagram
    participant Client as Ss / 策略 / Dumper
    participant Md as md_exchange_imp_t
    participant CTP as 厂商 Md API

    Client->>Md: send(SUB_MKT, receptor)
    Md->>CTP: SubscribeMarketData
    CTP-->>Md: OnRspSubMarketData
    Md->>Client: recv(ACK_MKT)
    Md->>Md: register_receptor(instr, receptor)
    CTP-->>Md: OnRtnDepthMarketData
    Md->>Md: 按合约哈希推进该分发线程的 SPSC 队列
    Md->>Md: 分发线程：找这个合约的 receptor，转换一次 market_data_t
    Md->>Client: recv(PUB_MKT)（按登记顺序推给各 receptor）
```

**录播**（`md_replayer_t`）：无柜台 SPI；`send(SUB_MKT)` 入队，`run()` 内 `process_subs()` 直接 `ACK_MKT` + 注册，再读文件 emit `PUB_MKT`。与实盘对上层 **接口一致**，故路径 A 仅替换 Md 来源即可（[BACKTEST.md §路径 A](../../../docs/BACKTEST.md)）。

要点：

- `md_monitor_t` 被 **`md_replayer_t`**、**`ftdc::md_exchange_imp_t`**、bridge 内 `ss_t` 复用，保证「同一合约多 receptor fan-out」语义一致。
- **订阅应答**：先在锁里改完订阅状态，再放锁回 `ACK_MKT`；成功的先回 ACK 再登记，receptor 不会先收到 tick。receptor 在 ACK 里退订就不再登记，在拒绝里重订会排进待订阅、再发给柜台。不带合约的错误应答只记日志，「订阅中」的以各自的应答为准。`SubscribeMarketData` 也放锁调，在调用里同步回应答的包装层同样不持锁回 ACK。
- **断线重订阅**：`OnFrontDisconnected` 记下要重订阅；重新登录成功后，订阅线程把断线前已订阅和还在订阅中的合约按 30 个一批重新订阅，成功只记 INFO、不再回 `ACK_MKT`；失败记 ERROR，该合约不再算已订上：有人再订就真的发给柜台，下次重新登录也会再补订，原来登记的 receptor 一直留着。补订还没回音时新来的订阅跟着补订的应答回 `ACK_MKT`。断线期间退订的合约不再订阅。回调名不同的行情 API 在 SPI 包装里转到 `OnFrontDisconnected`：XTP `OnDisconnected`、REM `OnEqsDisconnected`。XTP / REM 的行情 API 不自动重连，模板也没有行情重连线程，这两种暂时用不上。
- **登录重试**：`OnFrontConnected` 发登录；请求没发出去（返回非 0）、应答被拒、10 秒没应答都算失败，记 ERROR（`cause=not_sent|rejected|no_answer`）、报 `md_login_failed`，隔 2、4、8 秒重发，最多重试 3 次（订阅线程到点醒来去发，断线中不发）；还不成就放弃，报 `md_login_gave_up`，这条连接上不再发，等 API 下次重连 `OnFrontConnected` 从头计。启动时构造函数等登录也按这个规则重发，30 秒内没登录上或放弃了就 Release API 抛异常。参数在受保护的虚函数 `login_retry_policy()`，只在没登录上时读，不在行情路径上。
- **tick 分发**（`utils/spsc_dispatch_pool.h`）：每个分发线程一条 SPSC 无锁队列（`thirdparty/spsc/spsc_new.h`，`kMdDispatchCapacity` = 1024 条），柜台回调线程是唯一的生产者（CTP 行情回调只在一个线程上来，Debug 版有断言）。每个 tick 拷一份原始行情、按合约哈希推进固定分发线程的队列（同一合约保序）；分发线程上找这个合约的 receptor、转换一次 `market_data_t`，再按登记顺序推给各 receptor。在分发线程上找 receptor：退订之后，还排在队列里的 tick 不再推给它（分发线程手上正在推的那一条除外）；ACK 先于登记，receptor 仍不会先收到 tick。队列满了柜台回调线程就等空位（不丢 tick，但这期间所有合约都停推），等之前记一条 WARN（每秒最多一条），等了 1 秒以上再记一条带时长的 WARN。
- **分发线程怎么等**（`md_dispatch_options_t`，CTP 适配器 `md_exchange_t` 有对应的构造函数）：`threads` 分发线程数（0 = 按 CPU 核数，建议 1～2）；`host_affinity` / `worker_affinity` 柜台回调线程和分发线程绑的核；`spin_us` 没活时先忙等多少微秒再睡，0（默认）马上睡，小于 0 一直忙等（交接最快，但每个分发线程占满一个核，要配隔离核，没配 `worker_affinity` 时记 WARN）。睡下和叫醒按「先置睡眠标志、全屏障、再查队列」/「先推、全屏障、再看标志」配对，不会漏叫醒。`shutdown()` 停分发线程时，队列里没推完的 tick 丢掉。
- **receptor 抛异常**：在分发线程（`PUB_MKT`）和柜台回调线程 / 订阅线程（`ACK_MKT`、拒绝）上回调时，异常记 ERROR（带合约）后接着推下一个，不让它漏到这些线程上把进程带走；`ACK_MKT` 里抛的照常登记。在调用方自己线程上回的 `AKU_MKT` 不拦，异常回到调用方。
- **绑核**：配置的核超出 `CPU_SETSIZE` 或机器核数时记 ERROR 跳过，全不能用就按没配置自动分；`pthread_setaffinity_np` 失败记 WARN，线程照常跑。
- **构造失败**：API 工厂为空抛 `std::invalid_argument`，工厂返回空指针抛 `std::runtime_error`；登录后起分发线程 / 订阅线程失败时先收掉已起的线程、Release API 再抛。登录日志不带经纪商、用户代码。
- **错误信息编码**：CTP 等 FTDC 系柜台的 `ErrorMsg` 是 GBK，交易 / 行情模板和 CTP 适配器写日志前用 `utils::gbk_to_utf8` 转成 UTF-8（撤单被拒、登录 / 认证失败、`OnRspError`、查询失败、订阅失败），只在出错路径上转，不影响行情和报单路径。
- Signal Server 向 Md 发 **`SUB_MKT`**；策略本地行情缓存走 Ss 的 **`SUB_SYM`**（`is_local=true`），不直连 Md——见 [SENDER_RECEPTOR.md §本地 vs 远程](../../../docs/SENDER_RECEPTOR.md#本地-vs-远程订阅)。

### 4.2 交易：`PLC_ORD` → `ORD_STS`

**实盘 / FTDC 模板**（`td_exchange_imp_t`）：

```mermaid
sequenceDiagram
    participant Ts as trade_server_t
    participant Td as td_exchange_imp_t
    participant CTP as 厂商 Td API

    Ts->>Td: send(PLC_ORD, per-order receptor)
    Td->>Ts: recv(ORD_STS NEW)
    Td->>CTP: ReqOrderInsert
    CTP-->>Td: OnRspOrderInsert / OnRtnOrder / OnRtnTrade
    Td->>Ts: recv(ORD_STS ACCEPT / PARTIAL / FILLED / REJECT …)
    Ts->>Ts: local_id 映射、风控链
    Ts-->>Strat: recv(ORD_STS)
```

**仿真 Td**（`td_market_t` / bridge 链路）：

```mermaid
sequenceDiagram
    participant Strat as regression_t
    participant Ts as trade_server_t
    participant Td as td_sim_i
    participant Md as md_replayer / bridge ss_t

    Strat->>Td: subscribe(contract) via SUB_SYM
    Md->>Td: recv(PUB_MKT)
    Strat->>Ts: PLC_ORD
    Ts->>Td: send(PLC_ORD)
    Td->>Ts: recv(ORD_STS NEW / ACCEPT)
    Note over Td: 每 tick 末 process_orders() 即时 FILLED
    Td->>Ts: recv(ORD_STS FILLED)
    Ts->>Strat: recv(ORD_STS)
```

bridge 在每个 tick 广播 `PUB_MKT` 后调用 **`td_->process_orders()`**，与实盘「tick 驱动撮合」时序对齐；详见 [bridge/README.md §4.1](../backtest/bridge/README.md#41-regression_fast_t典型批量回测)。

### 4.3 相关 `msg_t` 速查（本目录）

| 类型码 | 名称 | 方向 | 说明 |
|--------|------|------|------|
| `0x0000` | `SUB_MKT` | → Md | 订阅合约；payload `subscription_t` |
| `0x0001` | `ACK_MKT` | Md → | 订阅结果 |
| `0x0002` | `PUB_MKT` | Md → | tick；`market_data_t` |
| `0x2002` | `SUB_SYM` | td_sim → Md/Ss | 仿真 Td 订行情（`is_local=true`） |
| `0x1000` | `PLC_ORD` | Ts → Td | 下单 |
| `0x1100` | `BAT_PLC_ORD` | Ts → Td | 批量下单（FTDC 模板逐笔按 `PLC_ORD` 发，见下） |
| `0x1001` | `ABT_ORD` | Ts → Td | 按 local_id 撤单 |
| `0x1002` | `EXT_ABT` | → Td | 按 exchange_id 外部撤单 |
| `0x1003` | `ORD_STS` | Td → Ts | 回报；`order_result_t` |
| `0x1004`+ | `QUE_ORD` / `*_STS` | ↔ | 查询与结果（POS/CUSCAP/…） |

---

## 5. FTDC 模板（`exchange/ftdc/`）

`md_exchange_imp_t` 与 `td_exchange_imp_t` 均为 **header-only 类模板**，通过模板参数绑定各券商的：

- `md_api_t` / `td_api_t`（`CreateFtdcMdApi` / `CreateFtdcTraderApi`）
- SPI 接口与 `*_field_t` 结构体
- 可选 `md_data_converter_t`（L1 / L5 / 扩展字段）

适配器典型写法（以 CTP 为例）：定义 `exchange_imp_t` 为 `md_exchange_imp_t<…>` 的私有子类，实现 `md_exchange_t::send` 转发至 `imp_.send`；Td 侧额外实现 `do_proto2td_order`、`do_td2proto_result` 等虚函数。完整列表见各 `src/adapters/*/md_exchange_t.cpp`。

| 模板 | 关键行为 |
|------|----------|
| `md_exchange_imp_t` | 连接 front、登录、订阅线程（每批最多 30 个，同一合约几个 receptor 只发一次）、`OnRtnDepthMarketData` → 按合约分发线程（一个 tick 一个任务、转换一次）→ `PUB_MKT`；receptor 异常记日志不外抛；分发队列满时告警；内置 `md_monitor_t`；断线重连、重新登录后重新订阅 |
| `td_exchange_imp_t` | 登录；`PLC_ORD`/`ABT_ORD`/`EXT_ABT`/`QUE_ORD`；`report_handle_t` 合并 PLACE/TRADE/ORDER/ACTION；映射表路由 `ORD_STS` |

### `td_exchange_imp_t`：下单 / 撤单 / 查询（与当前代码一致）

**`PLC_ORD`（`plc_mutex_` 临界区）**

1. `do_proto2td_order` 生成柜台单号（CTP 为 OrderRef）  
2. `track_order` 用适配器的 `do_get_local_id` 把柜台单号解析成 `local_id`，再登记进在途委托表 `tracked_orders_`（快照、接收者、成交去重键同在一项）和 `order_ids_`（local_id → 柜台单号）。单号格式和解析由适配器成对提供：默认按十进制解析（CTP、REM、XTP），USTP 的本地报单号是 16 进制串，自己按 16 进制解析  
3. 通过逐单接收者发送 `ORD_STS/NEW`。接收者已携带系统订单号，Ts 用回报中的 Td 单号建立双向映射。
4. `do_submit_order` → `ReqOrderInsert`。API 同步返回非 0（请求没发出去，如 CTP 流控 -2 / -3）时，模板按报单失败回 `REJECT` 并移出在途表

**`BAT_PLC_ORD`**：没有柜台实现批量报单接口，模板把批量里的每一笔按 `PLC_ORD` 逐笔发，每笔各自登记、各自回报。

**`ABT_ORD`**：`find_tracked(local_id)` 取柜台单号和 `exchange_id`（只复制这几个字段，不复制整条快照）→ `abt_mutex_` 下 `do_submit_cancel` → `ReqOrderAction`；同步返回非 0 时回 `CANCEL_REJECTED`，订单仍在途。失败回报按发撤单前查到的柜台单号投递，不依赖适配器能否从撤单结构里取出单号（REM / XTP 取不出）。

**`EXT_ABT`**：要求非空 `exchange_id`；`find_tracked_by_exch_id` 按交易所单号找在途委托（逐个比对），已知单重绑 local_id，未知单写入 `ext2receptor_`；再 `do_submit_cancel`。同步返回非 0 时按撤单被拒处理：已知单回给原订单的接收者，未知单回给发起方（需要适配器实现 `do_get_action_exch_id`）。

**`MONEY_TRANS_ORD`**：没有柜台实现银证转账，收到记 ERROR，不静默丢弃。

**委托离开在途跟踪**：终态（或接收方已失效）时模板从映射表删掉委托，然后不持锁调适配器的 `do_forget_order(local_id)`，适配器借此清掉按委托记下的撤单标识等。

**同步返回码约定**：`ReqOrderInsert` / `ReqOrderAction` 返回 0 表示请求已发出，非 0 为错误码。返回值约定不同的柜台在自己的 API 包装里换算，例如 XTP 成功时返回订单号、失败时返回 0，包装里换成 0 / `GetApiLastError()`。

**连接状态（`TD_SESSION`）**：模板在 `OnFrontConnected` 推 `CONNECTED`，`OnRspUserLogin` 推 `LOGGED_IN` / `LOGIN_FAILED`，`OnFrontDisconnected` 推 `DISCONNECTED`（带断开原因码）。断线回调名不同的柜台在 SPI 包装里转到 `OnFrontDisconnected`：REM `OnDisConnection`、XTP `OnDisconnected`；USTP 本身就是 FTDC 回调。

**登录与重连**：`OnFrontConnected` 后模板发登录（需要认证的柜台先认证，CTP 认证成功后由适配器调 `request_login()`）；登录请求没发出去（返回非 0）或认证失败时推 `LOGIN_FAILED`。API 自己会重连的柜台（CTP、USTP）重连后照常走 `OnFrontConnected` → 登录。不会自己重连的柜台覆盖 `needs_reconnect()` 返回真并实现 `do_reconnect()`：首次登录成功后模板起一个重连线程，断线后按 `reconnect_delay(attempt)`（默认 1 秒起翻倍、最多 30 秒）的间隔不持锁调 `do_reconnect()`，直到重新登录成功或 `shutdown()`（`shutdown()` 先 join 这个线程再释放 API）。目前接入的是 XTP（重新 `Login` 并换上新 session）；REM 还没有（实盘只用 CTP，暂缓）。

**`QUE_ORD`**：分配 `request_id`，按查询种类建好空结果（`make_query_result`），连同接收方和原始请求登记进 `pending_queries_`，再调适配器的 `do_query_action_with_id` 发请求。适配器在应答回调里用 `pending_result<结果类型>(request_id)` 取出缓冲追加行，最后一包调 `complete_query`（或 `finish_query` / `fail_query_rsp`）收尾：成功时带 `succeed` 的结果置 true 后交付，失败时丢掉已收的行、交付 `succeed=false` 的空结果。请求没发出去（返回非 0）同样按失败交付。断线（`OnFrontDisconnected`）时还在等应答的查询随旧会话作废，全部按失败交付，发起方据此重试（Ts 的启动持仓 / 挂单快照按失败重试，盘中资金核对等下一轮）。同一查询只交付一次，迟到的应答找不到缓冲直接忽略。应答不带请求号的柜台（REM 的费率 / 合约 / 委托查询）在发请求时记下请求号。

**`handle`（回报）**：按 OrderRef 查内部单；找不到且为 ORDER 类型时按交易所单号走 `ext2receptor_`；`done` 时擦映射。

| 锁 / 表 | 用途 |
|---------|------|
| `mutex_` | 模板私有：在途委托表、外部撤单表、登录 CV、登录应答、查询登记。适配器用自己的锁，登录应答经 `login_response()` 取副本（`login_rsp_`、请求号也是模板私有） |
| `plc_mutex_` | 单笔下单串行（含 NEW 回调） |
| `report_mutex_` | 回报更新在途快照，与撤单前读快照里的交易所单号串行 |
| `abt_mutex_` | 撤单 API 串行 |
| `tracked_orders_` / `order_ids_` | 柜台单号 → 在途委托（快照、接收者、成交去重键）；local_id → 柜台单号。都是 `unordered_map`，回报不再分别查三张表 |
| `ext2receptor_` | 外部撤单（未知内部单）回报路由 |
| `pending_queries_` | 请求号 → 接收方、原始请求、结果缓冲 |

CTP 适配器补充：撤单标识两张表（本会话在途委托按 local_id 记交易所代码和 OrderSysID，委托离开跟踪时清掉；其他会话 / 上次运行的在途委托按 OrderSysID 记交易所代码，供 `EXT_ABT`，终态时清掉）、登录 `MaxOrderRef` + 结算确认。详见 [ADAPTERS.md § CTP Td](../../../docs/ADAPTERS.md#ctp-td-行为要点ctptd_exchange_tcpp)。

非 FTDC 厂商（如部分 L2 适配器）可**不**使用本模板，自行实现 `sender_i` 并填充 `market_data_t`（仍建议复用 `md_monitor_t` 若需多订阅者 fan-out）。

---

## 6. Python 与 C++ 入口

| Python | C++ | 说明 |
|--------|-----|------|
| `mkt.Md(..., type=mkt.Md.CTP)` | `ctp::md_exchange_t` | 柜台 Md；type 见 ADAPTERS |
| `mkt.Td(..., type=mkt.Td.CTP)` | `ctp::td_exchange_t` | 柜台 Td |
| `simulator.MdReplayer([paths])` | `md_replayer_t` | `.run(steps)` 推进回放 |
| `simulator.TdMarket(md, slippage)` | `td_market_t` | bridge 默认仿真 Td |
| `simulator.TdPats(md)` | `td_pats_t` | PATS 仿真 |
| `mkt.TdRander(seed, pass_rate, reject_rate)` | `td_rander_t` | Ts 压测；`reject_rate` 默认 0，NEW 后直接 REJECT 的概率 |

组装示例（与 [pricer/README.md](../pricer/README.md) 一致）：

```python
# 实盘
md = mkt.Md(ip=..., broker=..., user=..., password=..., type=mkt.Md.CTP)
td = mkt.Td(ip=..., broker=..., user=..., password=..., type=mkt.Td.CTP)
ss = mkt.Ss(md, multithread=False)
ts = mkt.Ts(td)

# 录播路径 A
md = mkt.MdReplayer(["/path/to/day.new"])
ss = mkt.Ss(md, multithread=False)
td = simulator.TdMarket(md, slippage=-2)
ts = mkt.Ts(td)
```

ctypes 绑定：`src/python/mkt.cpp`（Md/Td 工厂）、`src/python/simulator.cpp`（录播与仿真 Td）。

---

## 7. 构建

本目录和 `backtest/exchange/` 的 `.cpp` 均编入 **`ploutus_core`**（[`src/core/CMakeLists.txt`](../CMakeLists.txt)）：

```
exchange/md_monitor_t.cpp
exchange/md_merger_t.cpp
backtest/exchange/md_replayer_t.cpp
backtest/exchange/td_sim_i.cpp
backtest/exchange/td_market_t.cpp
backtest/exchange/td_pats_t.cpp
backtest/exchange/td_rander_t.cpp
```

`ftdc/*.h` 为模板头文件，随适配器 TU 实例化；**不**单独编目标。

---

## 8. 相关文档

| 资源 | 说明 |
|------|------|
| [ADAPTERS.md](../../../docs/ADAPTERS.md) | **适配器能力矩阵权威**、Python `mkt.Md`/`mkt.Td` type |
| [SENDER_RECEPTOR.md](../../../docs/SENDER_RECEPTOR.md) | `sender_i`/`receptor_i`、本地订阅、`MdReplayer` 角色 |
| [E2E_PIPELINE.md](../../../docs/E2E_PIPELINE.md) | 七阶段全链路；阶段 1 Md、阶段 5 下单 |
| [BACKTEST.md](../../../docs/BACKTEST.md) | 路径 A/B、`MdReplayer` vs bridge、`td_sim_i` 选型 |
| [bridge/README.md](../backtest/bridge/README.md) | `td_sim_i` 在回测中的 `process_orders` 时序 |
| [signal/README.md](../signal/README.md) | Ss 向 Md 发 `SUB_MKT` |
| [TRADE_SERVER.md](../../../docs/TRADE_SERVER.md) | Ts 转发 `PLC_ORD`、映射 `ORD_STS` |
| [CI_REPLAY.md](../../../docs/CI_REPLAY.md) | 录播小样与 `MdReplayer` 冒烟 |
| [MODULES.md](../../../docs/MODULES.md) | `exchange/` 术语与 Md/Td 缩写 |
| [src/core/README.md](../README.md) | ploutus 核心总览 |

```bash
# 录播 + C++ demo（含 md_replayer / td_market）
bash scripts/build-replay.sh
cmake --build build --target demo_historical_tick_replay demo_bridge_marketdata -j

# exchange 层单测（md_replayer / td_rander / td_pats / td_console）
cmake --build build --target ut -j$(nproc)
./build/ploutus/ut "[exchange]"
```
