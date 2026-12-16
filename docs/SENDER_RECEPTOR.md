# Sender / Receptor 通信模型

> **权威范围**：ploutus 全链路的**消息收发抽象**——`sender_i`、`receptor_i`、`msg_t` 信封、本地/远程订阅语义，以及一条 tick 从行情到策略的完整路径。  
> **payload 字段与 proto 定义**见 [PROTOBUF.md](PROTOBUF.md)；模块缩写见 [MODULES.md](MODULES.md)。

---

## 导读

如果你刚接触 ploutus，不必先啃柜台 SDK 或 CMake 细节。**先把整条数据流想成「寄信」**：每个模块只认两样东西——**信封**（`msg_t`：写明消息类型 + 指向内容的指针）和**收发规则**（`sender_i` 发、`receptor_i` 收）。行情、信号、下单、回报，全都走同一套规则；换 CTP 为 XTP、插入 ZMQ 中继、或改用录播文件，上层策略接口不变。

**一句话总结**：ploutus 用 **`msg_t` 信封** 装 Protobuf 业务体，用 **`sender_i::send` + `receptor_i::recv`** 在 Md / Ss / Ts / 策略之间传递；策略通过 Signal Server **本地订阅**（`is_local=true`）收因子，不直连行情源。

---

## 核心接口

### `msg_t` — 消息信封

定义于 [`src/core/protobuf/msg_t.h`](../src/core/protobuf/msg_t.h)：

```cpp
struct msg_t {
    enum { SUB_MKT = 0x0000, PUB_MKT = 0x0002, PLC_ORD = 0x1000, SUB_SIG = 0x2000, ... } type;
    void* buf;   // 指向 protobuf 对象或内部缓冲
};
```

| 字段 | 含义 |
|------|------|
| `type` | 消息类型码（见下文码表）；决定 `buf` 里是什么结构 |
| `buf` | 业务 payload 的指针，通常是已解析的 protobuf C++ 对象地址 |

可以把 `type` 想成信封上的**标签**（「行情推送」「下单请求」「因子更新」），`buf` 是信封里的**正文**。

### `sender_i` — 发送方

定义于 [`src/core/interface/sender_i.h`](../src/core/interface/sender_i.h)：

```cpp
class sender_i {
public:
    virtual void send(protobuf::msg_t& req, std::shared_ptr<receptor_i> receptor) = 0;
};
```

**调用方式**：构造好 `msg_t`，调用对方的 `send`，并传入一个 `receptor_i` 指针——对方处理完后，会回调这个 receptor 的 `recv`，把响应或推送消息送回来。

常见实现：`md_exchange_t`、`td_exchange_t`、`signal_server_t`、`trade_server_t`、`md_replayer_t`、bridge 里的替身 Ss 等。

### `receptor_i` — 接收方

定义于 [`src/core/interface/receptor_i.h`](../src/core/interface/receptor_i.h)：

```cpp
class receptor_i {
public:
    virtual void recv(const protobuf::msg_t& resp) = 0;
};
```

**回调方式**：收到消息后根据 `type` 分支处理（订阅确认、tick、因子、委托回报等）。

常见实现：`regression_t`（策略）、`trade_server_t`（同时是 sender 也是 receptor）、`cacher_t` / `md_cacher_t`（本地订阅缓存）、`order_handler_t` 等。

### `lifecycle_i` — 关停

定义于 [`src/core/interface/lifecycle_i.h`](../src/core/interface/lifecycle_i.h)：有后台线程的组件（Ts、策略、Md、Ss、Td 适配器）实现 `shutdown()`，停掉自己的线程并在调用线程上 join；幂等，不得在组件自己的线程上调用。进程里一般不直接调，而是把组件登记到运行时 `engine_t`（Python `mkt.Engine`），由它按 策略 → Md → Ss → Ts → Td 的顺序统一关停，见 [runtime/README.md](../src/core/runtime/README.md)。

### 链式包装（了解即可）

`receptor_chain_i` / `receptor_wchain_i` 可把多个 receptor 串成链，用于转发或组合回调。日常读代码时知道「消息可以经中间层再转给下一级」即可。

---

## 为什么这样设计

| 设计点 | 好处 |
|--------|------|
| **统一信封 `msg_t`** | Md、Td、Ss、Ts、中间件、Python 绑定共用一种线协议，调试和落盘一致 |
| **sender + receptor 分离** | 发请求时带上「回信地址」，天然支持异步回调（柜台 tick、委托回报都是推送） |
| **类型码分区** | `0x000x` 行情、`0x100x` 交易、`0x200x` 信号，一眼看出消息归属 |
| **Protobuf payload** | 业务字段在 `.proto` 里演进，信封结构保持稳定 |
| **本地订阅 `is_local`** | 同进程内用 `cacher_t` + `pinger_t` 缓存因子并在批次末发一次空脉冲，策略从指针读值，省去每次更新都把完整 `signal_t` 推到策略侧 |

核心原则：**上层只依赖接口，不依赖具体柜台或传输方式**。适配器把厂商 API 翻译成 `msg_t`；ZMQ/AMQP 线上仍是相同 protobuf 字节。

---

## 架构图

```mermaid
flowchart TB
    subgraph envelope["统一信封"]
        MT["msg_t<br/>type + buf"]
    end

    subgraph iface["收发接口"]
        S["sender_i::send"]
        R["receptor_i::recv"]
    end

    subgraph sources["数据源 / 柜台"]
        Md["md_exchange_t<br/>Md / ZmqMd / MdReplayer"]
        Td["td_exchange_t<br/>Td"]
    end

    subgraph services["核心服务"]
        Ss["signal_server_t<br/>Ss"]
        Ts["trade_server_t<br/>Ts"]
    end

    subgraph consumer["策略层"]
        Strat["regression_t<br/>Strategy / Pricer"]
    end

  MT --> S
  S --> R

  Md -->|"PUB_MKT"| Ss
  Ss -->|"PUB_SIG"| Strat
  Strat -->|"PLC_ORD"| Ts
  Ts --> Td
  Td -->|"ORD_STS"| Ts
  Ts --> Strat

  Strat -.->|"SUB_SYM / SUB_SIG<br/>is_local=true"| Ss
  Ss -.->|"SUB_MKT"| Md
```

**数据方向简述**：

- **下行（推送给策略）**：Md → Ss（tick）→ Ss 算因子 → Strategy（`PUB_SIG`）；本地订阅时 tick/因子经 `md_cacher_t` / `cacher_t` + `pinger_t` 在批次末各打一次脉冲（`buf` 可为空）。
- **上行（策略主动）**：Strategy → Ts（`PLC_ORD` / `ABT_ORD`）→ Td → 柜台；回报 `ORD_STS` 沿原路回到 Strategy。

---

## 本地 vs 远程订阅

订阅消息里有一个布尔字段 **`is_local`**（见 [`subscription_t.proto`](../src/core/protobuf/subscription_t.proto)）。策略侧默认 **`is_local=true`**（见 [`subscriber_t.cpp`](../src/core/pricer/strategy/subscriber_t.cpp)）。

**一句话**：本地订阅**不是**把策略和 Signal Server 合成一个模块，仍是两个对象；Ss 侧用 `cacher_t` + `pinger_t` 把因子写进缓存结构，批次末发一次 **`PUB_SIG` 空脉冲**（`buf=nullptr`），策略从 `signals_` 等指针读最新值——省的是「每次因子更新都把完整 `signal_t` 推到策略 receptor」以及跨进程 IPC，**不是**全链路零序列化。

### 常见误解

| 误解 | 实际情况 |
|------|----------|
| 「策略和 Signal Server **合并成一个模块**再推送」 | **仍是两个对象**（`signal_server_t` 与 `regression_t`），只是同进程、走本地订阅路径 |
| 「本地模式 = **完全不序列化**」 | 内部仍用 Protobuf 结构（`signal_t`、`market_data_t` 等）；本地路径省的是**策略侧**反复收到大 payload 的 `recv`，以及跨进程传递 |
| 「远程模式每次因子变就推一条 `PUB_SIG` 是浪费，本地应该也一样」 | 远程用 **`merger_t`** 把多条 `signal_t` 链成一批再发**带 payload** 的 `PUB_SIG`；本地用 **pinger 空脉冲 + 指针读缓存**，语义不同 |

### 行为对比

| | **本地订阅** `is_local=true` | **远程订阅** `is_local=false` |
|---|------------------------------|-------------------------------|
| **典型场景** | 策略与 Ss **同一进程**（`prc.Strategy` + `mkt.Ss`） | Python 调试客户端、跨进程、SignalDumper 等 |
| **SUB_SYM（订合约行情）** | Ss 向 Md 订阅时，回调经 **`md_cacher_t`** 缓存最新 tick；`pinger_t` 在批次结束时发 **`PUB_MKT` 脉冲**（`buf` 可为空） | Md 的 `PUB_MKT` **直接**回调请求方 receptor |
| **SUB_SIG（订因子）** | 因子值写入 **`cacher_t`** 缓存；`pinger_t` 在 tick 批次结束时发 **`PUB_SIG` 空脉冲**（`buf=nullptr`）；策略在 `recv` 里从 **`signals_` 指针**读最新因子 | **`merger_t`** 链式挂载各 `signal_t`，批次结束发 **一条带 payload 的 `PUB_SIG`**（内含 protobuf 列表） |
| **谁设置** | `subscriber_t::subscribe_symbol/signal` 自动 `set_is_local(true)` | 自行构造 `subscription_t` 且不置 local，或显式 `false` |

### 省什么、不省什么

| 维度 | 本地 `is_local=true` | 远程 `is_local=false` |
|------|----------------------|------------------------|
| **跨进程 IPC** | ✅ 同进程虚拟调用，无 ZMQ/共享内存等 | ❌ 需跨进程或跨语言边界传递消息 |
| **策略侧每次因子更新的 payload** | ✅ 批次内多次 `bingo`，**一次**空脉冲；策略读缓存指针 | ❌ 每批通过 `merger_t` 组装 **完整 `signal_t` 列表** 再 `recv` |
| **Ss 内部 protobuf 结构** | ❌ 仍用 `signal_t` 等结构存储与计算 | ❌ 同样使用 protobuf 结构 |
| **线上 / 落盘序列化** | 本地路径不涉及；若另有 ZMQ 中继则仍按线协议 | ✅ 适合调试、录包、外部消费者读完整 payload |

**为什么要本地模式？**  
同进程里 Signal Server 可能服务多个策略，且 tick 与因子计算在同一地址空间。本地模式把最新快照缓存在 `cacher_t` / `md_cacher_t`：因子更新只写缓存并 `pinger_t::bingo()`，**tick 批次全部算完后** `pinger_t::stop()` 才触发策略 `recv(PUB_SIG)`（或 `PUB_MKT`），与因子计算批次对齐，避免每个 tick、每个因子都穿透多层回调并把大 struct 交给策略。

**策略不直连 Md**：策略只跟 Ss 说话（`SUB_SYM` / `SUB_SIG`），由 Ss 统一向 Md 订合约并算因子。这是架构上的刻意分层，见根 [README §数据流](../README.md#数据流实盘)。

---

## 完整例子：一条 tick 从 Md 到 Strategy

以下假设实盘：`mkt.Md` + `mkt.Ss(md)` + `prc.Strategy(..., ts, ss)`，策略已 `start()` 并订阅了合约与因子（本地模式）。

```mermaid
sequenceDiagram
    participant CTP as 柜台 SDK
    participant Md as md_exchange_t
    participant Ss as signal_server_t
    participant Cache as md_cacher_t + pinger_t
    participant Calc as calc_t / map_reducer_t
    participant Strat as regression_t

    Note over Strat,Ss: 启动阶段
    Strat->>Ss: send(SUB_SYM, is_local=true)
    Ss->>Md: send(SUB_MKT, mcacher)
    Md-->>Cache: recv(ACK_MKT)
    Cache-->>Strat: recv(ACK_MKT)
    Strat->>Ss: send(SUB_SIG, is_local=true)
    Ss->>Ss: 注册 calc + batcher

    Note over CTP,Strat: 运行时 — 一条 tick
    CTP->>Md: 厂商行情回调
    Md->>Ss: recv(PUB_MKT) 经 map_reducer 分发
    Ss->>Calc: 用 tick 更新因子
    Calc->>Cache: 更新 cacher / bingo
    Cache->>Strat: pinger stop → recv(PUB_SIG) 脉冲
    Strat->>Strat: recv() 内更新逻辑，可能经 order_handler 下单
```

**逐步说明**：

1. **柜台推 tick**  
   CTP/XTP 等 SDK 回调进入 `md_exchange_t`，封装为 `msg_t{PUB_MKT, &market_data_t}`。

2. **Md → Ss**  
   Signal Server 在启动时已向 Md 订阅相关合约（`SUB_MKT`）。tick 进入 Ss 的 `map_reducer_t`，按合约分发给挂在上面的 **`calc_t`**（因子计算器）。

3. **Ss 内计算因子**  
   `calc_t` 根据 `signals.conf` 里的算法（如 `bv`、`tv`）更新因子值；结果写入 **`cacher_t`**，并通知 **`pinger_t::bingo()`**。

4. **本地脉冲到策略**  
   批次结束时 `pinger_t::stop()` 触发，策略的 `regression_t::recv` 收到 `PUB_SIG`（**`buf=nullptr` 的空脉冲**）；策略不从 `buf` 解析 protobuf，而是从 **`signals_` 等内部指针**读本批次已更新好的因子快照（远程订阅则相反：`merger_t` 组装的 `signal_t` 列表在 `buf` 里）。

5. **策略决策（可选）**  
   若需下单，`order_handler_t` 通过 `trade_server_t::send(PLC_ORD, ...)` 走 Ts → Td 链路（与 tick 路径独立，见 [TRADE_SERVER.md](TRADE_SERVER.md)）。

**回放场景**：把 `md_exchange_t` 换成 **`MdReplayer`**，仍发送 `PUB_MKT`，后续 Ss → Strategy 路径相同（见 [BACKTEST.md](BACKTEST.md)）。

---

## 关键组件角色表

| 组件 | 类型 | 角色 |
|------|------|------|
| **`msg_t`** | 结构体 | 信封：`type` + `buf` |
| **`sender_i`** | 接口 | 发消息并指定回调 receptor |
| **`receptor_i`** | 接口 | 收消息，按 `type` 处理 |
| **`md_exchange_t`** | sender + receptor | 行情接入：订阅/推送 `SUB_MKT` / `PUB_MKT` |
| **`td_exchange_t`** | sender + receptor | 交易接入：`PLC_ORD` / `ORD_STS` 等 |
| **`signal_server_t`** | sender | 因子服务：收 `SUB_SYM`/`SUB_SIG`，推 `PUB_SIG` |
| **`trade_server_t`** | sender + receptor | 交易服务：风控、local_id、转发 Ts↔Td |
| **`md_replayer_t`** | sender | 录播：按时间重放 `PUB_MKT` |
| **`subscriber_t`** | 混入类 | 策略侧封装 `SUB_SYM`/`SUB_SIG`（默认 local） |
| **`regression_t`** | receptor | 策略主体：`recv` 处理 `PUB_SIG` 等 |
| **`md_cacher_t`** | receptor | 本地行情缓存 + 转发 ACK/PUB 脉冲 |
| **`cacher_t`** | receptor | 本地因子缓存：写入 `signal_t` 快照，配合 pinger 批次脉冲 |
| **`pinger_t`** | batcher | 批次内多次 `bingo`，`stop` 时触发一次空脉冲 `recv`（本地路径） |
| **`merger_t`** | receptor | 远程订阅：链式挂载 `signal_t`，批次末组一条带 payload 的 `PUB_SIG` |
| **`calc_t`** | 内部 | 单因子计算，挂在 `map_reducer_t` 上 |
| **`order_handler_t`** | 辅助 | 策略下单入口，对接 Ts |

Python 侧：`mkt.Md` / `mkt.Td` / `mkt.Ss` / `mkt.Ts` 包装上述 C++ 对象；`prc.Strategy` 挂载 `regression_t`（见 [pricer/strategy/README.md](../src/core/pricer/strategy/README.md)）。

---

## 消息类型码表

权威定义：[`msg_t.h`](../src/core/protobuf/msg_t.h)。下表为速查；各 type 对应的 protobuf 字段见 [PROTOBUF.md](PROTOBUF.md)。

### 行情 Md（`0x000x`）

| 类型码 | 名称 | 方向 | 说明 |
|--------|------|------|------|
| `0x0000` | `SUB_MKT` | → Md | 订阅合约 |
| `0x0001` | `ACK_MKT` | Md → | 订阅确认 |
| `0x0002` | `PUB_MKT` | Md → | tick / 深度推送 |
| `0x0003` | `UNS_MKT` | → Md | 退订 |
| `0x0004` | `AKU_MKT` | Md → | 退订确认 |

### 交易 Td（`0x100x`–`0x101x`）

| 类型码 | 名称 | 说明 |
|--------|------|------|
| `0x1000` | `PLC_ORD` | 下单 |
| `0x1100` | `BAT_PLC_ORD` | 批量下单（FTDC 柜台逐笔按 `PLC_ORD` 发，各自回报） |
| `0x1001` | `ABT_ORD` | 按 local_id 撤单 |
| `0x1002` | `EXT_ABT` | 按 exchange_id 撤单 |
| `0x1003` | `ORD_STS` | 委托/成交回报 |
| `0x1004`–`0x1011` | `QUE_ORD` … `MONEY_TRANS_ORD` | 查询与证券资金划转（并非所有柜台支持） |
| `0x1013` | `PRC_LMT` | 当日涨跌停（`price_limit_t`）：策略 → Ts，只在涨跌停变化时发（通常一天一次）；仿真柜台收到直接忽略 |
| `0x1012` | `TD_SESSION` | 柜台连接状态（`td_session_t`）：Td → Ts → 下过单的策略；柜台实现 `td_session_source_i` 时才有（CTP、REM、USTP、XTP） |

### 信号 Ss（`0x200x`）

| 类型码 | 名称 | 说明 |
|--------|------|------|
| `0x2000` | `SUB_SIG` | 订阅因子 |
| `0x2001` | `ACK_SIG` | 订阅确认 |
| `0x2002` | `PUB_SIG` | 因子值推送 |
| `0x2003` | `SUB_SYM` | 订阅 symbol（Ss 内部转 `SUB_MKT`） |
| `0x2004` | `UNS_SIG` | 退订因子 |
| `0x2005` | `AKU_SIG` | 退订因子确认 |
| `0x2006` | `UNS_SYM` | 退订 symbol |

### 策略 Ts（`0x300x`）

| 类型码 | 名称 | 说明 |
|--------|------|------|
| `0x3000` | `SUB_STR` | **TODO**，头文件中尚未启用 |
| `0x3001` | `ACK_STR` | **TODO**，头文件中尚未启用 |

---

## 生活类比

| 概念 | 类比 |
|------|------|
| **`msg_t`** | 标准快递信封：外面贴「文件类型」标签，里面装具体文件 |
| **`sender_i::send`** | 去邮局寄信，并留下回信地址 |
| **`receptor_i::recv`** | 收信人拆信阅读并处理 |
| **`md_exchange_t`** | 报社——订报（`SUB_MKT`）后持续送报（`PUB_MKT`） |
| **`signal_server_t`** | 编辑部——读 raw 新闻（tick），排版成专栏（因子 `PUB_SIG`） |
| **`trade_server_t`** | 银行柜台——审核你的汇款单（风控）再交给清算（Td） |
| **`is_local=true`** | 编辑部与读者在同一栋楼：改稿只更新内部门户（cacher），定稿后按铃（pinger 空脉冲）通知读者自己去看，不必每次改一个字都复印整期杂志送上门 |
| **`MdReplayer`** | 重播录像带——画面仍是「报纸」，只是来源不是 live |

---

## 相关文档

| 主题 | 文档 |
|------|------|
| **Protobuf 字段** | [PROTOBUF.md](PROTOBUF.md) |
| **全链路业务** | [E2E_PIPELINE.md](E2E_PIPELINE.md) |
| **模块缩写** | [MODULES.md](MODULES.md) |
| **Signal Server** | [signal/README.md](../src/core/signal/README.md) |
| **策略订阅** | [pricer/strategy/README.md](../src/core/pricer/strategy/README.md) |
| **Trade Server** | [TRADE_SERVER.md](TRADE_SERVER.md) |
| **中间件** | [ZMQ.md](ZMQ.md)、[AMQP.md](AMQP.md) |
| **回测录播** | [BACKTEST.md](BACKTEST.md) |
| **学习路径** | [LEARNING.md](LEARNING.md) |
| **文档总索引** | [docs/README.md](README.md) |

**新人建议阅读顺序**：[MODULES.md](MODULES.md) → **本文** → [E2E_PIPELINE.md](E2E_PIPELINE.md) → [PROTOBUF.md](PROTOBUF.md)（查字段时）。
