# src/core — ploutus 业务核心

`src/core/` 是 **ploutus**（CMake 工程名 / Python 包名）的 C++ 业务核心：行情与交易抽象、Signal Server、Trade Server、策略（pricer）、回测 bridge、文件 journal、Protobuf 消息与 `sender_i` / `receptor_i` 通信模型均在此实现。仓库 Git 名称为 **mintrade**，与 ploutus 为同一代码库（见根目录 [README.md](../../README.md)）。

柜台 SDK 对接在 [`src/adapters/`](../adapters/)；Python 策略与运维脚本在 [`src/python/scripts/`](../python/scripts/)，经 **`libc_mod.so`**（ctypes）调用本目录编译出的对象。对外稳定 C++ 头文件通过 [`include/ploutus/`](../../include/ploutus/) 发布（symlink 指向本目录各模块）。

---

## 在整体架构中的位置

```mermaid
flowchart TB
    subgraph ext["外部 · 柜台"]
        SDK["柜台 SDK<br/>CTP · XTP · REM · USTP …"]
    end

    subgraph adapters["src/adapters/"]
        Adp["厂商适配器<br/>md_exchange_t / td_exchange_t"]
    end

    subgraph exchange["src/core/exchange"]
        Ex["Md / Td 抽象<br/>回放 · 仿真 · FTDC 骨架"]
    end

    subgraph services["src/core · 服务层"]
        direction LR
        Ss["signal/<br/><b>Signal Server</b><br/>因子计算 · PUB_SIG"]
        Ts["trade/<br/><b>Trade Server</b><br/>下单 · 撤单 · 查询 · 策略挂载"]
    end

    subgraph apps["src/core · 策略与数据"]
        direction LR
        Pricer["pricer/<br/>TickDumper · CondTrader<br/>regression_t 策略族"]
        Bridge["bridge/<br/>录播 + 仿真 TD 回测"]
        DB["db/<br/>文件 journal 落盘"]
    end

    subgraph py["Python 2.7 · src/python/scripts/"]
        Scripts["mkt.py · prc.py · db.py"]
        CMod["ctypes → libc_mod.so"]
    end

    SDK --> Adp --> Ex
    Ex --> Ss & Ts
    Ss --> Pricer
    Ts --> Pricer
    Ex -.-> Bridge
    Pricer --> DB

    Scripts --> CMod
    CMod -.->|"绑定"| Ex
    CMod -.-> Ss
    CMod -.-> Ts
    CMod -.-> Pricer
    CMod -.-> Bridge
    CMod -.-> DB

    classDef ext fill:#eef2ff,stroke:#4338ca,stroke-width:2px,color:#1e1b4b
    classDef adapter fill:#e0f2fe,stroke:#0369a1,stroke-width:2px,color:#0c4a6e
    classDef core fill:#ecfdf5,stroke:#059669,stroke-width:2px,color:#064e3b
    classDef svc fill:#fff7ed,stroke:#ea580c,stroke-width:2px,color:#7c2d12
    classDef app fill:#fef3c7,stroke:#d97706,stroke-width:2px,color:#78350f
    classDef py fill:#f5f3ff,stroke:#7c3aed,stroke-width:2px,color:#4c1d95

    class SDK ext
    class Adp adapter
    class Ex core
    class Ss,Ts svc
    class Pricer,Bridge,DB app
    class Scripts,CMod py
```

核心设计：**一切请求/回调走 `protobuf::msg_t` + `i::sender_i::send` + `i::receptor_i::recv`**，payload 为对应 `.proto` 序列化后的缓冲区（`msg_t.buf`）。概念导读见 [docs/SENDER_RECEPTOR.md](../../docs/SENDER_RECEPTOR.md)。

---

## 目录结构

```
src/core/
├── CMakeLists.txt          # ploutus_core 静态库、proto 生成、Python pb2 目标
├── interface/              # sender_i、receptor_i、lifecycle_i、serializer 抽象
├── protobuf/               # msg_t、.proto、db 序列化辅助
├── exchange/               # 实盘侧行情/交易交换层：订阅登记、行情主备、FTDC 实现骨架
│   └── ftdc/               # md/td exchange 通用实现（适配器可复用）
├── backtest/               # 只给回测 / 联调用（见 backtest/README.md）
│   ├── exchange/           # 录播 md_replayer_t、仿真 Td（td_sim_i / td_market_t / td_pats_t）、td_rander_t
│   └── bridge/             # 回测 bridge（regression / fast / v3）
├── signal/                 # Signal Server、因子算法
│   └── algorithm/          # bv_t、rel_t、ret_t … 各因子实现
├── trade/                  # 每账户一个交易核心（见 trade/README.md）
│   ├── server/             # trade_server_t：命令队列、下单撤单、快照与对账、恢复、拆单、账户关卡、柜台连接
│   ├── ledger/             # 账本：order_ledger_t（在途单）、position_book_t（持仓）、margin_book_t（保证金）
│   ├── risk/               # 风控：risk_config_t、order_rules_t 规则链、account_guard_t 账户级关卡
│   ├── order/              # 订单流转：order_router_t 回报路由、order_journal_t 流水、split_order_t 反手拆单
│   └── self_trade/         # self_trader_t 本地撮合（不经 Ts 风控）
├── runtime/                # actor_t 单线程执行器、engine_t 组件统一关停
├── monitor/                # alert_center_t 告警中心（限流、日志 / JSONL 出口）
├── pricer/                 # 策略层：regression_t、下单链、信号 / 模型 dump
│   └── strategy/           # regression_t 及子逻辑、order_handler_t 等（见 strategy/README.md）
├── tools/                  # 工具：tick / 查询落盘、条件单、Python 回调桥接、交易控制台 Tcon
├── fix/                    # FIX 消息类型（头文件；broker_t 等 WIP，未编入 ploutus_core）
│   ├── types/              # fix_types、optional_field、utc_timestamp
│   ├── component/          # instrument、order_qty_data
│   └── single_general_order_handling/  # new_order_single_t、execution_report_t
├── db/                     # journal 抽象与 filesys 实现
├── time/                   # 日历、交易时段、时钟、duration_t
├── conf/                   # 配置加载
├── log/                    # 日志（spdlog + bundled fmt）
├── utils/                  # 各类 conf/策略/风控解析器、序列化、线程池、endian_t.h
├── os/                     # 定时器、字符串、文件流封装（内部）
```

> **通用基础能力：** 文件系统、`noncopyable`、`circular_buffer` 用 Boost；字节序 `utils/endian_t.h`；时长 `time/duration_t.h`；日志 `log/logger_t.h`（spdlog/fmt）。详见 [include/ploutus/README.md](../../include/ploutus/README.md)。

构建产物关系：

| 产物 | 说明 |
|------|------|
| **`ploutus_core`** → **`libs/libploutus_core.a`** | 实盘、回测都用的部分：时间、日志、配置、Protobuf、策略（`pricer/`）、信号、Ts（`trade/`）、运行时、工具类（`tools/`）、`exchange/md_monitor_t` |
| **`ploutus_live`** → **`libs/libploutus_live.a`** | 只给实盘：多路行情合并 `exchange/md_merger_t`；柜台模板 `exchange/ftdc/` 是头文件。适配器和行情中间件链这个库，它再带上 `ploutus_core` |
| **`ploutus_backtest`** → **`libs/libploutus_backtest.a`** | 只给回测：`backtest/` 下的仿真柜台、行情回放、bridge；链它会带上 `ploutus_core` |
| **`ploutus_all`** → **`libs/libploutus.a`** | 上面三个库合成的汇总库，给仓库外还按旧名链接的工程用；仓库内的目标不链它 |
| **`libc_mod.so`** | 在 `src/python/` 中由 `c_mod` 目标链接三个库、适配器 `.a`、中间件等，输出到 **`build/ploutus/libc_mod.so`** |

依赖方向只能是 实盘 → 核心、回测 → 核心：`ploutus_core` 里的代码不能 include `backtest/` 或 `exchange/md_merger_t.h`，实盘和回测也互不依赖。新加的 `.cpp` 按这个规则放进 `src/core/CMakeLists.txt` 里对应的列表。
| **生成头 / pb2** | Protobuf C++ 头在 build 树；Python `*_pb2.py` 在 `build/ploutus/protobuf/` |

---

## 模块说明

### `interface/`

全链路 IO 抽象：

| 类型 | 作用 |
|------|------|
| `i::sender_i` | `send(msg_t & req, shared_ptr<receptor_i> receptor)` — 发请求并在回调中收响应 |
| `i::receptor_i` | `recv(const msg_t & resp)` — 处理下行消息 |
| `receptor_chain_i` / `receptor_wchain_i` | 可链式转发的 receptor 包装 |
| `serializable_i` / `serializer_i` | 序列化接口，供 db、录播等使用 |
| `i::lifecycle_i` | `shutdown()` — 停掉组件自己的后台线程；幂等、在调用线程上 join、不得在组件自己的线程上调用。由 `runtime::engine_t` 统一调度 |

几乎所有服务（Md、Td、Signal Server、Trade Server、Replayer、Bridge）均实现或组合 `sender_i` / `receptor_i`。

### `protobuf/`

| 内容 | 说明 |
|------|------|
| `msg_t` | 消息信封：`type`（类型码）+ `buf`（payload 指针） |
| `*.proto` | `market_data_t`、`order_t`、`signal_t`、`query_t`、`subscription_t` 等 |
| `db_t` / `storage_t` | 与 journal 落盘相关的序列化 |
| `order_result_ops` | order_result_t 累计状态辅助函数（init/apply_fill/apply_cancel/force_done） |

**类型码分区**（见 `protobuf/msg_t.h`）：

| 区间 | 用途 | 示例 |
|------|------|------|
| `0x000x` | 行情 MD | `SUB_MKT`、`PUB_MKT`、`UNS_MKT` |
| `0x100x` | 交易 TD | `PLC_ORD`、`ABT_ORD`、`ORD_STS`、`QUE_ORD` … |
| `0x200x` | 信号 SS | `SUB_SIG`、`PUB_SIG`、`SUB_SYM` … |
| `0x300x` | 策略 TS | 部分 TODO（`SUB_STR` 等未完全启用） |

### `exchange/`

行情与交易**交换层**（与具体柜台解耦的 core 逻辑）：订阅登记 `md_monitor_t`、行情主备 `md_merger_t`、FTDC SPI 模板 `ftdc/*_imp_t`；录播 `md_replayer_t` 和仿真 `td_sim_i` 在 `backtest/exchange/`（命名空间不变）。**连柜台**的 `md_exchange_t` / `td_exchange_t` 在 `src/adapters/<vendor>/`，通常私有继承 FTDC 模板并转发 `sender_i::send`。

架构、`SUB_MKT`/`PUB_MKT`/`PLC_ORD`/`ORD_STS` 流、仿真 Td 选型与 Python 入口见 **[exchange/README.md](exchange/README.md)**；适配器能力矩阵见 [ADAPTERS.md](../../docs/ADAPTERS.md)（勿重复厂商表）。

### `signal/`

**Signal Server（信号服务，`signal_server_t`）**：订阅行情、计算因子、推送 `signal_t`。

| 组件 | 说明 |
|------|------|
| `signal_server_t` | 实现 `sender_i`；处理 `SUB_SIG` / `PUB_SIG` 等 |
| `calc_t` / `map_reducer_t` / `merger_t` | 计算与合并、多订阅去重 |
| `cacher_t` / `pinger_t` | 缓存与心跳 |
| `algorithm_factory_t` | 按配置实例化算法 |
| `algorithm/*_t` | 具体因子（如 `bv_t`、`rel_t`、`ret_t`、`vi_t` …） |

Python 侧：`mkt.Ss(md)` 封装对应 C++ 对象。

架构、数据流、`signals.conf` 与 `SUB_SIG` 本地/远程语义见 **[signal/README.md](signal/README.md)**；12 种 `var` 算法详见 **[algorithm/README.md](signal/algorithm/README.md)**。

### `trade/`

**Trade Server（交易服务，`trade_server_t`）**：接 TD、统一下单/撤单/查询、风控与账本。

按职责分五个子目录（见 [trade/README.md](trade/README.md)），对外头文件 `<ploutus/trade/<子目录>/xxx.h>`。

| 组件 | 子目录 | 说明 |
|------|--------|------|
| `trade_server_t` | `server/` | 同时实现 `sender_i` 与 `receptor_i`；编排规则链、账本、路由；单测 [`tests/trade/trade_server_test.cpp`](../../tests/trade/trade_server_test.cpp) |
| `order_rules_t` | `risk/` | 5 条准入规则链：价格限制 → 开平方向和可平量 → 持仓上限 → 保证金 → 自成交 |
| `order_ledger_t` | `ledger/` | 唯一权威账本（门面，一把锁）：在途单、id 双向映射、外部单、限额；持仓和保证金交给下面两块 |
| `position_book_t` | `ledger/` | 账本里的持仓：各合约多空、按策略持仓、柜台快照、盘中持仓对账（连续两次不一致才算） |
| `margin_book_t` | `ledger/` | 账本里的保证金：预算、保证金率、按成交计保证金、资金对账 |
| `order_router_t` | `order/` | `local_id → receptor` 回报路由（weak_ptr 表 + 锁外回调） |
| `self_trader_t` | `self_trade/` | 自成交压测：**本地 waiting 不经 Ts 风控**；转发 Ts 后走完整规则链（见 [TRADE_SERVER.md](../../docs/TRADE_SERVER.md) §self_trader_t） |
| `account_state_t` | `server/` | 账户状态视图：`trade_server_t::account_state()` 在工作线程上拍下的一份只读快照（Td 连接、交易开关、在途单、持仓、保证金、各对账告警是否在报） |

Python 侧：`mkt.Ts(td)`；回报路由**唯一机制**是 `send(..., receptor)` 登记的按单 receptor（无策略名表）。**线程**：Ts 是 Actor / 单写者——所有 public 入口只把命令投进 mailbox 后返回，唯一工作线程（`runtime::actor_t`）串行执行，状态只在该线程内修改（见 [TRADE_SERVER.md §线程与并发](../../docs/TRADE_SERVER.md#线程与并发)）。进程退出前由 `runtime::engine_t` 关停，见下节。

### `runtime/`

运行时层：管理各组件的后台线程，见 **[runtime/README.md](runtime/README.md)**。

| 组件 | 说明 |
|------|------|
| `actor_t` | 单工作线程执行器：命令队列（双缓冲批处理，只在线程睡着时唤醒）+ 命名定时任务；Ts 和 FAST 模式的延迟下单各用一个 |
| `engine_t` | 登记 Md / Td / Ss / Ts / 策略，`shutdown()` 按 策略 → Md → Ss → Ts → Td 关停并 join 线程；Python `mkt.Engine` |

### `monitor/`

监控与告警，见 **[monitor/README.md](monitor/README.md)**。进程里唯一的 `alert_center_t` 收各组件的告警（来源 + 告警码 + 级别），同一来源同一告警码 5 秒内只送一次并记被压掉的次数，送到登记的出口：默认写日志，实盘 demo 设 `PLOUTUS_ALERT_FILE` 时另写 JSONL 文件。

### `pricer/`

消费行情/信号并驱动策略或工具类（名称来自历史「定价/策略」层，不仅限于报价）。**层总览**见 **[pricer/README.md](pricer/README.md)**；Strategy 执行细节见 **[pricer/strategy/README.md](pricer/strategy/README.md)**。

| 组件 | 说明 |
|------|------|
| `tick_t` / `bar_t` | Tick / Bar 结构 |
| `broker_t` | 经纪通道辅助（FIX `NewOrderSingle` / `ExecutionReport`；**源码在树内，未编入 `ploutus_core`**） |
| `pricer/strategy/regression_t` | 团队主策略：多子逻辑文件（`*_logic.cpp`、`*_init.cpp`）；架构见 **[strategy/README.md](pricer/strategy/README.md)** |
| `order_handler_t` / `position_monitor_t` / `losswin_handler_t` | 下单、持仓监控、止盈止损链 |
| `strategy_engine_t` | 策略事件线程：Disruptor 环形缓冲，行情 / 因子 / 回报按到达顺序在一个线程上处理；实盘 demo 默认开 |
| `signal_dumper_t` / `model_dumper_t` | 信号与模型 dump |

Python：`prc.Strategy`、`prc.PricerX`、`prc.TickDumper` 等。

### `tools/`

不在主链路上的工具类，命名空间沿用原来的（`ploutus::pricer`、`td_console_t` 是 `ploutus::console`），头文件写 `#include <ploutus/tools/...>`。

| 组件 | 说明 |
|------|------|
| `tick_dumper_t` / `query_dumper_t` | Tick、查询结果落盘 |
| `cond_trader_t` | 条件单 |
| `callback_pricer_t` / `callback_market_t` / `callback_trader_t` | 回调式 Pricer 基类（Python `PricerX` 可继承） |
| `td_console_t` | 交互式交易控制台（Tcon） |

### `backtest/`

只给回测和联调用的代码，实盘不依赖它：`backtest/exchange/` 是录播 Md 和仿真 Td，`backtest/bridge/` 是回测引擎。索引见 **[backtest/README.md](backtest/README.md)**；旧路径 `exchange/<仿真类>.h`、`bridge/*.h` 暂留转发头。

#### `backtest/bridge/`

在**仿真 TD + 录播行情**上驱动 `regression_t`，用于回测统计（PnL、成交笔数等），区别于仅用 `MdReplayer` 存 tick。

| 类型 | 说明 |
|------|------|
| `bridge_t` | 抽象：添加策略、`run()`、查询 PnL/成交统计 |
| `bridge_marketdata_t` | 行情注入 |
| `regression_t` / `regression_fast_t` / `regressionv3_t` | 不同回测实现变体 |

架构与消息流见 **[bridge/README.md](backtest/bridge/README.md)**。Python：[`src/python/scripts/backtest.py`](../python/scripts/backtest.py)。C++ 单测 **`[bridge]`×14**（smoke/feed/v3/aggregate），见 [tests/README.md](../../tests/README.md#regression--bridge-专节)。

### `db/`

持久化抽象：

| 类型 | 说明 |
|------|------|
| `db_i` | 按合约名管理 `storage_i` |
| `storage_i` / `journal_i` / `entry_i` | 存储与日志条目接口 |
| `db/filesys/*` | `FileSysDb`、文件 journal 实现（示例 `replay.py` 常用） |

未 symlink 到 `include/ploutus/`，但 Python `db.FileSysDb` 通过 `libc_mod` 暴露。

### `time/`

交易日历、交易时段、时钟与区间：`calendar_time_t`（日历时刻）、`trading_hours_t`（交易时段）、`clock_range_t`（钟点区间）、`duration_t`（时长）、`utils.h`（钟点换算）。回测、策略初始化与「是否交易时段」判断依赖此模块。

### `conf/`

`conf_t`：加载与访问运行配置（与 `utils/conf_parser_t` 等配合）。示例配置见仓库根 `config/`（`*.example.*`）。

### `json/`

`ploutus::json`（`<ploutus/json/json.h>`）：对仓库自带 **simdjson 5.4.1** 的封装。`document_t` 读文件/字符串，读入时兼容注释、末尾逗号和 UTF-8 BOM，重复键取后者并打 WARN；`as_int` / `as_double` / `as_string` / `as_bool` 等取值沿用原 jsoncpp 规则（缺键或 null 给默认值，类型不对抛 `std::runtime_error`）；`to_json` 按键名排序输出，`merged_json` 实现 `conf.merge` 的合并规则；`writer_t` 按插入顺序拼 JSON。规则详见 [docs/CONFIG.md](../../docs/CONFIG.md#json-解析规则)。

### `log/`

`logger_t`：对 **spdlog 1.15** 的封装（异步线程池 + `spdlog/fmt` 格式化，含枚举 formatter）。Python `ploutus.log` 对应 C++ 侧绑定。`instance_tag("模块", 实例名)` 生成带实例的标签（如 `[trade_server:account_a]`）。`log_throttle_t.h`：按键限频的日志闸门，给会随 tick 重复的拒单日志用，见 [docs/LOGGING.md](../../docs/LOGGING.md)。

### `utils/`

横切工具与解析器：

| 类别 | 代表类型 |
|------|----------|
| 配置解析 | `conf_parser_t`、`strategy_parser_t`、`signal_parser_t`、`symbol_parser_t`（`risk.conf` 由 `trade/risk/risk_config_t` 解析） |
| 序列化 | `line_serializer_t`、`date_serializer_t`、`stream_serializer_t` |
| 数据分析 | `data_analyzer_t`（bridge / 回测统计） |
| 并发 | `lf_thread_pool.h`（`boost::circular_buffer`）、`dist_thread_pool.h`（ZMQ / AMQP 行情）、`spsc_dispatch_pool.h`（FTDC 行情，每个分发线程一条 SPSC 无锁队列）、`worker_count.h` |
| 字节序 | `endian_t.h`（项目内实现，替代原 compat endian） |
| 编码 | `gbk_to_utf8`：柜台 GBK 文本（CTP `ErrorMsg` 等）转 UTF-8 写日志，iconv，每线程一个句柄，只用在出错路径 |
| 其他 | `csv_t`（内联 tokenizer）、`closure_t`、`obj_pool.h`、`container_monitor.h` |

### `os/`

内部 OS 封装：`timer_i`、`string_s`、`fstream.h`。供 exchange、db 等使用，**非**公共稳定 API。

### `fix/`

轻量 **FIX 4.x 风格消息类型**（仅头文件，命名空间 `ploutus::fix`）：

| 路径 | 说明 |
|------|------|
| `message_i.h` | 消息基类：`msg_type()` |
| `types/fix_types.h` 等 | `side_t`、`ord_type_t`、`exec_type_t` 等枚举与标量包装 |
| `component/instrument_t.h`、`order_qty_data_t.h` | 合约与数量组件 |
| `single_general_order_handling/new_order_single_t.h` | MsgType=D，供 `broker_t::open` / `close` |
| `single_general_order_handling/execution_report_t.h` | MsgType=8，供 `broker_t::recv` |
| `market_data/market_data_request_t.h` | MsgType=V；[`tests/fix/market_data_request_test.cpp`](../../tests/fix/market_data_request_test.cpp)（`[fix][market_data]`） |
| `market_data/market_data_snapshot_full_refresh_t.h` | MsgType=W，FIX 全量行情快照 |
| `component/md_req_grp_t.h`、`instrmt_md_req_grp_t.h` | MarketDataRequest 重复组组件 |

**未 symlink 到 `include/ploutus/`**；core 内部以 `#include "fix/..."` 引用。当前 **`broker_t.cpp` 不在 `CMakeLists.txt`**，默认构建不会链接 FIX 路径；主生产链路仍使用 Protobuf `msg_t` + Trade Server。

### 未编入 `ploutus_core` 的源码

以下 `.cpp` 存在于 `src/core/` 但 **不在** [`CMakeLists.txt`](CMakeLists.txt) 的 `ploutus_core` 源列表中，默认全量构建**不会**编译进 `libploutus.a`：

| 文件 | 说明 |
|------|------|
| `pricer/broker_t.cpp` | FIX 下单辅助（`NewOrderSingle` / `ExecutionReport`）；依赖 `fix/single_general_order_handling/*`；**刻意不编入**默认构建，主链路仍走 Protobuf `msg_t` + Trade Server |

`logger_t` 文件落盘行为见 [`tests/core/logger_test.cpp`](../../tests/core/logger_test.cpp)（`ploutus_ut`，标签 `[logger]`）。

---

## 消息流：`msg_t` 与 sender / receptor

典型路径：**策略或上层服务** 构造 `msg_t`（设置 `type` 与序列化后的 `buf`），调用下层 `sender_i::send`；下层异步或同步处理后，对传入的 `receptor_i` 调用 `recv` 回传响应（如 `ACK_MKT`、`PUB_MKT`、`ORD_STS`）。本地订阅、`pinger_t` 脉冲、tick 到策略的逐步说明见 [docs/SENDER_RECEPTOR.md](../../docs/SENDER_RECEPTOR.md)。

```mermaid
sequenceDiagram
    autonumber

    box rgba(255,247,237,0.55) 下单链路 · Trade Server
        participant Strat as Strategy / Pricer<br/>regression_t
        participant Ts as Trade Server<br/>trade_server_t
        participant Td as td_exchange<br/>adapter
    end

    box rgba(236,253,245,0.55) 因子链路 · Signal Server
        participant Ss as Signal Server<br/>signal_server_t
        participant Md as md_exchange<br/>MdReplayer
    end

    Note over Strat,Md: 统一信封 msg_t · sender_i::send → receptor_i::recv

    rect rgb(255,251,235)
        Note right of Strat: 上行：策略 → 柜台
        Strat->>+Ts: send(PLC_ORD, receptor)
        Ts->>Ts: sm → pm → sc → om 风控链
        Ts->>+Td: send(PLC_ORD, Ts as receptor)
        Td-->>-Ts: recv(ORD_STS)
        Ts-->>-Strat: recv(ORD_STS)
    end

    rect rgb(240,253,244)
        Note right of Strat: 下行：行情 → 因子 → 策略
        Strat->>+Ss: send(SUB_SIG, receptor)
        Ss->>+Md: send(SUB_MKT, Ss internal receptor)
        Md-->>-Ss: recv(PUB_MKT)
        Ss->>Ss: calc / merge algorithms
        Ss-->>-Strat: recv(PUB_SIG)
    end
```

行情-only 回放（无 Trade Server）时，链路简化为：`MdReplayer.send(SUB_MKT)` → `PUB_MKT` → `TickDumper` 的 receptor。

---

## 与 `src/adapters/`、`src/python/` 的关系

| 目录 | 关系 |
|------|------|
| **`src/adapters/<vendor>/`** | 实现连接具体柜台的 `md_exchange_t` / `td_exchange_t`（或包装 `exchange/ftdc`）。编译为 `libctp.a` 等，**链接进 `libc_mod.so`**。core **不**包含厂商 SDK 头文件路径。 |
| **`src/middleware/`** | ZMQ / AMQP 行情服务，转发 `msg_t` 形态行情；可选链接。 |
| **`src/python/scripts/`** | `mkt.py`（Md/Td/Ss/Ts）、`prc.py`（Strategy/PricerX）、`db.py`、`c_mod.py`（加载 `libc_mod.so`）。构建时复制到 `build/ploutus/`。 |
| **`include/ploutus/`** | 稳定头的 symlink 源；改 core 公共 API 后需 `scripts/create-include-symlinks.sh`。 |

原则：**改柜台行为 → adapters**；**改业务语义、消息、Signal Server/Trade Server、策略 → core**；**改启动脚本、运维 → src/python/scripts 或 examples**。

---

## 构建说明

`src/core/CMakeLists.txt` 定义 `ploutus_core` / `ploutus_live` / `ploutus_backtest` 三个静态库和汇总库 `libs/libploutus.a`（见上文「构建产物关系」）、Protobuf 生成与 Python `*_pb2.py` 目标。每个库由同名 `_objs` 对象库打包，汇总库复用同一批 `.o`，不重复编译。**编译命令与脚本**见 **[scripts/README.md](../../scripts/README.md)**（权威）；验证产物：

```bash
ls -la libs/libploutus_core.a libs/libploutus_live.a libs/libploutus_backtest.a libs/libploutus.a build/ploutus/libc_mod.so
bash scripts/run-ploutus.sh python2 -c "from ploutus import c_mod; print('ok')"
```

`ploutus_core` 依赖：Threads、protobuf、spdlog、simdjson、Boost.Filesystem；`ploutus_live` / `ploutus_backtest` 只多依赖 `ploutus_core`。

---

## 推荐学习路径

按由浅入深阅读（详见 [`docs/LEARNING.md`](../../docs/LEARNING.md)）：

| 阶段 | 建议 |
|------|------|
| 概念 | [SENDER_RECEPTOR.md](../../docs/SENDER_RECEPTOR.md) → `protobuf/msg_t.h` → `interface/sender_i.h` / `receptor_i.h` → `backtest/exchange/md_replayer_t.h` |
| 服务 | `signal/signal_server_t.h` → `trade/server/trade_server_t.h` |
| 策略 | [pricer/strategy/README.md](pricer/strategy/README.md) → `regression_t.h` + `utils/*_parser_t.h` |
| 回测 | `backtest/bridge/bridge_t.h` + Python `backtest.py` |
| 动手 | [`src/examples/README.md`](../examples/README.md)：`replay.py` → `trade_server.py` → `test_pricerx.py` |

命名约定：[`docs/NAMING.md`](../../docs/NAMING.md)（`*_t` 类型、`*_i` 接口、`#include <ploutus/...>`）。

---

## 相关文档

| 文档 | 内容 |
|------|------|
| [pricer/README.md](pricer/README.md) | Pricer 层：目录、Signal Server/Trade Server 连接、工具类与 demo 索引 |
| [pricer/strategy/README.md](pricer/strategy/README.md) | Strategy 执行层：`regression_t`、`pricer_type`、配置与测试 |
| [signal/README.md](signal/README.md) | Signal Server 架构、`signals.conf`、`SUB_SIG` |
| [signal/algorithm/README.md](signal/algorithm/README.md) | 12 种因子 `var` 算法（`bv`/`tv`/`rel` 等） |
| [CONFIG.md](../../docs/CONFIG.md) | 四类 JSON 配置（signals / symbol / strategy / risk） |
| [TRADE_SERVER.md](../../docs/TRADE_SERVER.md) | Trade Server：下单、id 映射、init_query |
| [SENDER_RECEPTOR.md](../../docs/SENDER_RECEPTOR.md) | sender/receptor 模型、本地订阅、tick 全链路 |
| [PROTOBUF.md](../../docs/PROTOBUF.md) | `msg_t` 类型码与 protobuf payload |
| [SIGNAL_TO_ORDER.md](../../docs/SIGNAL_TO_ORDER.md) | 因子 → 下单：`exec_mode`、手数、`PLC_ORD` 链 |
| [E2E_PIPELINE.md](../../docs/E2E_PIPELINE.md) | 七阶段全链路业务 |
| [LEARNING.md](../../docs/LEARNING.md) | 分阶段学习指南（环境、架构、示例、单测） |
| [BACKTEST.md](../../docs/BACKTEST.md) | 带因子回测路径 A/B |
| [CI_REPLAY.md](../../docs/CI_REPLAY.md) | 录播冒烟与 CI 对齐 |
| [ADAPTERS.md](../../docs/ADAPTERS.md) | 13 适配器能力矩阵、Python `type` 0 起编号 |
| [VENDOR_SDK.md](../../docs/VENDOR_SDK.md) | 柜台 SDK 路径与 CMake 跳过行为 |
| [ADAPTERS_UPGRADE.md](../../docs/ADAPTERS_UPGRADE.md) | 适配器 SDK 升级流程 |
| [AMQP.md](../../docs/AMQP.md) | AMQP 行情分发 |
| [ZMQ.md](../../docs/ZMQ.md) | ZeroMQ 行情分发 |
| [examples/README.md](../examples/README.md) | Python/C++ 示例索引与覆盖度 |
| [include/ploutus/README.md](../../include/ploutus/README.md) | 公共头 symlink 与 API 策略 |
| [NAMING.md](../../docs/NAMING.md) | 命名与 include 规范 |
| [CONTRIBUTING.md](../../docs/CONTRIBUTING.md) | 构建选项、单测、`build-ut` |
| [tests/README.md](../../tests/README.md) | 单测：`build-ut`、用例清单、Catch2 标签 |
| [tests/README.md § 单测 C++ 格式规范](../../tests/README.md#单测-c-格式规范) | 单测排版范本 |
| [CPP_STYLE.md](../../docs/CPP_STYLE.md) | C++ 排版与注释规范（include、继承冒号、namespace） |
| [TROUBLESHOOTING.md](../../docs/TROUBLESHOOTING.md) | 构建/运行排错 |
| [scripts/README.md](../../scripts/README.md) | 构建/运行脚本 |
| [PYTHON_MIGRATION.md](../../docs/PYTHON_MIGRATION.md) | Python 3 迁移（规划） |
| [docs/README.md](../../docs/README.md) | `docs/` 分类索引 |
| 根目录 [README.md](../../README.md) | 项目总览、构建与目录结构 |

单测：详见 **[tests/README.md](../../tests/README.md)**（`build-ut`、`ploutus_ut`、Catch2 标签）；学习路径见 [LEARNING.md](../../docs/LEARNING.md) Phase 8。
