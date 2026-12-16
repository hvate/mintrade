# Strategy 执行层（`src/core/pricer/strategy/`）

**Strategy 执行层** 是 ploutus 实盘与回放链路中的 C++ 策略实现：消费 Signal Server（Ss）本地缓存的行情与因子，经 `order_handler_t` 向 Trade Server（Ts）发单，并维护持仓、PnL 与止盈止损。团队主策略为 **`regression_t`**，按 `strategy.conf` 中 `pricer_type` 分派到多份子逻辑（`*_logic.cpp` / `*_init.cpp`）。

Python 入口为 `prc.Strategy(name, day, ts, ss)`，对应 C++ `regression_t::new_strategy`。完整回测（仿真 TD + 录播行情 + PnL 统计）见 [bridge/README.md](../../backtest/bridge/README.md) 与 [BACKTEST.md](../../../../docs/BACKTEST.md)；本页描述 **策略执行架构** 与配置语义。

---

## 1. 目录用途

| 职责 | 说明 |
|------|------|
| 策略主体 | `regression_t`：实现 `receptor_i`，继承 `subscriber_t`，按 tick 驱动交易逻辑 |
| 下单链 | `order_handler_t` → 可选 `losswin_handler_t` → `regression_t` |
| 持仓与风控 | `position_monitor_t` 跟踪成交、滑点、PnL；`regression_t` 内 `risk_param_t` 控 max_loss |
| 订阅封装 | `subscriber_t` 向 Ss 发 `SUB_SYM` / `SUB_SIG`（`is_local=true`） |
| 研究落盘 | `signal_dumper_t`、`model_dumper_t` 订阅因子/行情写入 journal |

命名空间：`ploutus::pricer::strategy`。公共头通过 [`include/ploutus/pricer/strategy/`](../../../../include/ploutus/) symlink 发布（若已运行 `scripts/create-include-symlinks.sh`）。

---

## 2. 在交易流水线中的位置

```
Md（md_exchange / MdReplayer）
    ↓ PUB_MKT
Ss（signal_server_t）          ← calc_t 计算因子
    ↓ PUB_SIG / 本地 cacher 脉冲（is_local=true）
Strategy（regression_t）       ← 本目录
    ↓ PLC_ORD / ABT_ORD（经 order_handler_t）
Ts（trade_server_t）
    ↓
Td（td_exchange / 仿真 TD）
```

策略 **不直连 Md**：行情与因子均经 Ss 的本地订阅（`subscriber_t` 设置 `is_local=true`），与 [signal/README.md](../../signal/README.md) 中 local 路径一致。`new_strategy` 不做任何向 Ts 的注册；ORD 回报路由由每次 `PLC_ORD` 的 `send(msg, receptor)` 隐式建立。

```mermaid
sequenceDiagram
    participant Md as Md / MdReplayer
    participant Ss as signal_server_t
    participant Strat as regression_t
    participant OH as order_handler_t
    participant LW as losswin_handler_t
    participant Ts as trade_server_t
    participant Td as td_exchange

    Strat->>Ss: SUB_SYM / SUB_SIG (is_local)
    Ss->>Md: SUB_MKT
    Md-->>Ss: PUB_MKT
    Ss-->>Strat: PUB_MKT / PUB_SIG 脉冲
    Strat->>Strat: pricer_type *_md_logic
    alt use_losswin
        Strat->>LW: recv(PUB_MKT)
        LW->>OH: 链式转发
    else
        Strat->>OH: recv(PUB_MKT)
    end
    OH->>Ts: send(PLC_ORD)
    Ts->>Td: send(PLC_ORD)
    Td-->>Ts: recv(ORD_STS)
    Ts-->>OH: recv(ORD_STS)
    OH-->>Strat: recv(ORD_STS) via receptor 链
```

### 2.1 策略事件线程（Strategy Engine）

实盘入口（`demo_ctp_live`、`demo_live_trading_system`）给每个策略建一个 [`strategy_engine_t`](strategy_engine_t.h)，对应架构图里的 Strategy Engine 和“策略回报队列”（全图见 [docs/ARCHITECTURE.md](../../../../docs/ARCHITECTURE.md)）：

| 生产者 | 入口 | 送什么 |
|--------|------|--------|
| Ss 行情 / 因子线程 | `feed_port()` | `ACK_MKT` / `PUB_MKT` / `ACK_SIG` / `PUB_SIG` / `AKU_*` |
| Ts 工作线程 | `report_port()`（策略回报队列） | `ORD_STS` / `TD_SESSION` |
| 任意线程 | `post()` | 任务（如 Ts 认领旧单后的回调） |

- **一个线程、一个顺序**：三类事件进同一个队列，策略只在事件线程上处理，`regression_t` 的状态不再被 Ss 线程和 Ts 线程同时改。
- **入队时拍快照**：`PUB_MKT` / `PUB_SIG` 入队时把 Ss 共享行情和各因子的当前值拷进格子，回报拷一份 protobuf。事件线程晚一点处理也看到的是到达那一刻的数据，不会读到更新的 tick，也不会漏 tick。
- **Ts 不等策略**：Ts 把回报投进队列就返回，策略慢不会拖住账户核心。
- **性能**：Disruptor 格子启动时一次建好（默认 4096 格，约 4 MB），生产者占格、原地填、发布，热路径上没有锁和内存分配；事件线程成批取。空闲等待方式可选 `blocking`（默认，不占 CPU）/ `phased` / `yielding` / `busy_spin`，可绑核。
- **队列满**：生产者记 ERROR（第 1、2、4、8… 次）并报告警 `strategy_queue_full`，让出 CPU 重试直到有空格，不丢事件。事件线程自己往满队列里投时当场同步处理，避免等自己。
- **停止**：`stop()` 后不再处理排队中的事件；`regression_t` 在 `shutdown` 和析构里调用。
- **不开的时候**：回测、单测、Python 不建引擎（`strategy_engine_config_t::threaded=false`），消息在调用方线程直接进 `regression_t::recv`，行为和以前一样。

为什么不用 moodycamel::ConcurrentQueue：它只保证同一生产者内的先后，行情和回报来自不同线程，跨生产者的到达顺序会乱；而且出队要把元素拷出来，Disruptor 可以在格子里原地处理。

开关（实盘 demo 的环境变量，见 [examples README](../../../examples/cpp/README.md)）：`PLOUTUS_STRATEGY_THREAD`（默认 1）、`PLOUTUS_STRATEGY_WAIT`、`PLOUTUS_STRATEGY_CPU`。

策略亏损超限时报告警：`strategy_max_loss`（critical）、`strategy_unrealized_max_loss`（warning），来源是 `strategy:<名字>`，见 [monitor/README.md](../../monitor/README.md)。

---

## 3. 核心类

| 类 | 文件 | 职责 |
|----|------|------|
| `broker_t` | `broker_t.*` | FIX 风格开平仓辅助（依赖 `src/core/fix/`；**默认构建未编入** `ploutus_core`） |
| `regression_t` | `regression_t.*` + `regression_t_initialization.cpp` | 主策略：`recv` 分发 ACK/PUB，维护行情 / 因子 / 时段 / 风控等公共状态，再交给交易模式；`start`/`stop`/`freeze`/`kill` |
| `pricer_mode_t` | `pricer_mode_t.*` + `modes/*_mode_t.cpp` | 交易模式基类与各 `pricer_type` 的子类：读本模式参数（`init`），处理 `on_market` / `on_signal` / `on_result`；`pricer_mode_t::create` 是 `pricer_type` → 类的唯一对照 |
| `order_handler_t` | `order_handler_t.*` | 实现 `receptor_wchain_i`；维护挂单表；`gfd_limit_order`、`smart_market_order` 等；向 Ts 发单 |
| `strategy_engine_t` | `strategy_engine_t.*` | 策略事件线程：Disruptor 多生产者环形缓冲，行情 / 因子 / 回报按到达顺序在一个线程上处理（见下文“策略事件线程”） |
| `losswin_handler_t` | `losswin_handler_t.*` | 止盈止损链：挂在 `order_handler_t` 与策略之间；BAR/TOP/VOLUME 等 `use_losswin` 类型使用 |
| `position_monitor_t` | `position_monitor_t.*` | 持仓、已实现/未实现 PnL、滑点、手续费 |
| `subscriber_t` | `subscriber_t.*` | 基类：`subscribe_symbol` / `subscribe_signal`（本地 Ss 订阅） |
| `signal_dumper_t` | `signal_dumper_t.*` | 按时段落盘 tick + 因子（`market_update` 研究） |
| `model_dumper_t` | `model_dumper_t.*` | 按 model 名落盘行情与信号快照 |

**状态与参数头文件**（无独立 `.cpp` 或仅内联）：

| 头文件 | 内容 |
|--------|------|
| `regression_stat_t.h` | `regression_stat_t`、`symbol_info_t`、各模式的 `*_param_t`、共用的 `param_t`（signal / bigsig） |
| `market_stat_t.h` | `signal_stat_t`、`bigsig_stat_t`、`bar_t` |
| `strategy_stat_t.h` | 测试类共用 stat |
| `utils.h` | 盘口有效性、`get_mid_px`、时间/checkpoint 辅助 |
| `signal_logic.h` | 因子拷贝、`update_cmpl_signal`、组合信号计算 |

**订单 receptor 链**（`setup_order_chain`）：

```
Ts → order_handler_t → [losswin_handler_t] → regression_t
```

`use_losswin==true` 时插入 `losswin_handler_t`；否则 `order_handler_t` 直接链到 `regression_t`。

---

## 4. `pricer_type` 列表

配置键 **`pricer_type`**（字符串）在 `regression_t_initialization.cpp` 中映射为 `regression_stat_t::pricer_type` 枚举，`pricer_mode_t::create` 据此建模式类；模式的 `init` 读本模式参数并设 `use_signal` / `use_bigsig` / `use_losswin`。

| 配置值 | 枚举 | 模式类文件 | 信号 | losswin | 概要 |
|--------|------|----------|------|---------|------|
| `NEXT_TICK_MR` | `NEXT_TICK_MR` | `modes/take_mode_t.cpp` | ✓ | ✗ | 下一 tick 均值回归（主路径） |
| `NEXT_TICK_MR_BIG_SIG` | `NEXT_TICK_MR_BIG_SIG` | `modes/take_mode_t.cpp` | ✓ | ✗ | MR + 大信号过滤 |
| `EARLY_NEXT_TICK_MR` | `EARLY_NEXT_TICK_MR` | `modes/fast_mode_t.cpp` | ✓ | ✗ | 提前 tick 的 MR 变体 |
| `SAME_TICK_TAKER` | `SAME_TICK_TAKER` | `modes/take_mode_t.cpp`（`same_tick_mode_t`） | ✓ | ✗ | 同 tick Taker（signal/md 同 exchange 时间戳触发 take） |
| `SAME_TICK_PATS` | `SAME_TICK_PATS` | `modes/pats_mode_t.cpp` | ✓ | ✗ | 同 tick PATS 模式 |
| `NEXT_TICK_SWING` | `NEXT_TICK_SWING` | `modes/swing_mode_t.cpp` | ✓ | ✗ | 摆动/ trailing 止盈止损 |
| `BAR_INTERVAL` | `BAR_INTERVAL` | `modes/bar_interval_mode_t.cpp` | ✓ | ✓ | 时间 bar + checkpoint 平仓 |
| `VOLUME_BAR` | `VOLUME_BAR` | `modes/volume_bar_mode_t.cpp` | ✓ | ✓ | 成交量 bar |
| `VOLUME_REVERSE` | `VOLUME_REVERSE` | `modes/volume_reverse_mode_t.cpp` | ✓ | ✓ | 放量反转 |
| `NEXT_TICK_TOP*` | `NEXT_TICK_TOP` | `modes/top_mode_t.cpp` | ✓ | ✓ | 前缀匹配 `NEXT_TICK_TOP` 的 TOP 策略族 |
| `DAILY_PLAIN` | `DAILY_PLAIN` | `modes/daily_mode_t.cpp` | ✗ | ✗ | 日频 plain score |
| `BAR_TOP` | `BAR_TOP` | `modes/bartop_mode_t.cpp` | ✓ | ✗ | Bar 级 TOP（需 `bar_size`） |
| `INTRADAY_VOLUME` | `INTRADAY_VOLUME` | `modes/intraday_volume_mode_t.cpp` | ✗ | ✓ | 日内成交量突破 |

**执行模式** `exec_mode`（字符串 → 枚举）：`LIMIT`、`AG_LIMIT`、`MARKET`、`GFD_LIMIT`。

未知 `pricer_type` 打 LOGE 后抛 `std::runtime_error`，`new_strategy` 失败。

`SAME_TICK_PATS` 用 take 参数（`take_param_t`），`take` / `low_take` 必填。

---

## 5. Python 绑定

绑定在 [`src/python/prc.cpp`](../../../python/prc.cpp)，Python 封装在 [`src/python/scripts/prc.py`](../../../python/scripts/prc.py)。

```python
from ploutus import *

conf.add("strategy", ploutus_env.config_path("strategy.conf"))
# 还需 symbol_list.conf、signals.conf、risk.conf 等

ts = mkt.Ts(td)
ss = mkt.Ss(md)
strat = prc.Strategy(STRATEGY_NAME, TRADING_DAY, ts, ss)
strat.start()
md.run()
strat.stop()
strat.show_pnl()
strat.set_max_loss(3000.0)
strat.set_trade_size(1)
```

| Python | C API / C++ |
|--------|-------------|
| `prc.Strategy(name, day, ts, ss)` | `new_strategy` → `regression_t::new_strategy` |
| `strat.start()` | `start_strategy` |
| `strat.stop()` / `freeze()` / `unfreeze()` | `stop_strategy` / `freeze_strategy` / `unfreeze_strategy` |
| `strat.show_*()` | `show_strategy_status` 等 |
| `prc.SignalDumper` / `prc.ModelDumper` | 对应 dumper 工厂 |

`Strategy` 继承 `Pricer`（`receptor_i` 包装）；Ts 没有策略名表，回报路由由 `send(..., receptor)` 按单建立，无需任何注册步骤。策略账由本地 `position_monitor_t` 独立维护（PLC_ORD 预扣 + ORD_STS 增量），**不回头查询 Ts**。

示例：[`src/examples/python/live/trade_server.py`](../../../examples/python/live/trade_server.py)、[`run_factor_replay.py`](../../../examples/python/backtest/run_factor_replay.py)。

---

## 6. 文件地图

```
src/core/pricer/strategy/
├── regression_t.h / regression_t.cpp          # 入口、recv 分发、生命周期、注册 Ts
├── regression_t_initialization.cpp            # init、按 pricer_type 建 mode_、订阅、trading_hours
├── pricer_mode_t.h / pricer_mode_t.cpp        # 交易模式基类（钩子、regression_t 状态别名）与工厂 create
├── modes/
│   ├── pricer_modes.h                         # 全部模式类声明 + pricer_type 对照表
│   ├── take_mode_t.cpp                        # NEXT_TICK_MR*、SAME_TICK_TAKER（same_tick_mode_t）
│   ├── fast_mode_t.cpp                        # EARLY_NEXT_TICK_MR（独立下单线程）
│   ├── pats_mode_t.cpp                        # SAME_TICK_PATS
│   ├── swing_mode_t.cpp                       # NEXT_TICK_SWING
│   ├── bar_interval_mode_t.cpp                # BAR_INTERVAL
│   ├── volume_bar_mode_t.cpp                  # VOLUME_BAR
│   ├── volume_reverse_mode_t.cpp              # VOLUME_REVERSE
│   ├── top_mode_t.cpp                         # NEXT_TICK_TOP*
│   ├── daily_mode_t.cpp                       # DAILY_PLAIN
│   ├── bartop_mode_t.cpp                      # BAR_TOP
│   └── intraday_volume_mode_t.cpp             # INTRADAY_VOLUME
├── order_handler_t.*
├── strategy_engine_t.*                       # 策略事件线程（Disruptor 队列、入队拍快照）
├── losswin_handler_t.*
├── position_monitor_t.*
├── subscriber_t.*
├── signal_dumper_t.* / model_dumper_t.*
├── regression_stat_t.h / market_stat_t.h / strategy_stat_t.h
├── utils.h / signal_logic.h
└── README.md                                  # 本文件
```

**拆分约定**：`regression_t` 只管各模式共用的部分（收消息、行情 / 因子 / 时段 / 涨跌停状态、风控、订单链）；每种 `pricer_type` 是 `modes/` 下一个 `pricer_mode_t` 子类，一个 `.cpp` 里放它的参数读取（`init_*_param`）、`on_market` / `on_signal` / `on_result` 与下单逻辑、`show_param`。模式自己的参数（`take_param_t` 等）是模式类的成员 `mode_param_`；`regression_t::param_` 只放各模式共用的 signal / bigsig 参数。模式类通过基类里与 `regression_t` 同名的引用成员（`stat_`、`param_`、`order_handler_` 等）读写策略状态。

新增模式：在 `pricer_modes.h` 声明子类、在 `modes/` 写实现、在 `pricer_mode_t::create` 登记、加进 `src/core/CMakeLists.txt`。行为回归用 [`tests/strategy/pricer_mode_golden_test.cpp`](../../../../tests/strategy/pricer_mode_golden_test.cpp)：13 种模式各跑一段确定的行情 / 信号，逐笔下单、撤单、成交与状态变化要和 `tests/strategy/golden/<模式>.txt` 一致（有意改行为时用 `PLOUTUS_UPDATE_GOLDEN=1` 重新生成并审 diff）。

配置解析不在本目录：[`src/core/utils/strategy_parser_t.*`](../../utils/strategy_parser_t.h) 读 `conf_t::get("strategy")`。

---

## 7. 与 bridge、Python strategy 的区别

| 维度 | **本目录 `regression_t`** | **`bridge::regression_host_t`** | **Python `strategy/` 包** |
|------|---------------------------|----------------------------|---------------------------|
| 路径 | `pricer/strategy/regression_t` | `backtest/bridge/regression_host_t` | `src/python/scripts/strategy/` |
| 运行环境 | 实盘 / 回放 + 真实或仿真 Ts | 录播 + **仿真 TD**，无真实 Ts | 纯 Python，`PricerX` 回调 |
| 通信 | `msg_t` + Ts/Ss `sender_i` | 内存 `feed(type, buffer)` 注入 protobuf | Python `Listener` + Ts/Md 回调 |
| 策略覆盖 | **全部** `pricer_type` | 包装同一 `core_t`，供回测统计 | 仅 `INTRADAY_VOLUME`（`IntradayBreakout`）等实验 |
| 典型入口 | `prc.Strategy` + `trade_server.py` | `backtest.py` / `bridge_t` | `strategy/factory.py`（非主链路） |

注意：`ploutus::pricer::strategy::regression_t` 是核心实现；回测适配器原来也叫 `regression_t`，已改名 `ploutus::bridge::regression_host_t`，内部持有 `shared_ptr<core_t>` 并用假 Ss/Td 喂消息。

主链路策略开发应改 **本目录 C++**；[`callback_pricer_t`](../callback_pricer_t.h) / `prc.PricerX` 适合快速 Python 原型，功能与性能不及 `regression_t` 全量类型。

[`broker_t`](../broker_t.h) 使用 [`src/core/fix/`](../../fix/) 的 `NewOrderSingle` / `ExecutionReport` 类型，为 FIX 通道实验代码；**`broker_t.cpp` 当前不在 `ploutus_core` 构建列表**，与 Ts 的 Protobuf `msg_t` 主路径并行存在，勿与 `order_handler_t` 混用。

---

## 8. 配置

### 8.1 加载方式

```python
conf.add("strategy", ploutus_env.config_path("strategy.conf"))
# 或 strategy_info.conf（回放/回测示例常用，格式相同，均写入 conf 段 "strategy"）
```

须先于 `prc.Strategy(...)` 构造加载；并配合 `signals.conf`、`symbol_list.conf`、`risk.conf`。

### 8.2 `strategy.conf` / `strategy_info.conf`

JSON 对象：**顶层键 = 策略名**（与 `prc.Strategy` 第一个参数一致）。示例见 [`config/strategy.conf`](../../../../config/strategy.conf)。

| 字段 | 必填 | 说明 |
|------|------|------|
| `pricer_type` | 是 | 见 §4 |
| `trade_symbol` | 是 | 端口名（如 `rb`），经 `symbol_parser_t` 解析合约 |
| `size` | 是 | 手数 |
| `max_loss` / `unrealized_max_loss` | 是 | 风控（tick 倍数，初始化时 × ticksize × multiplier × size） |
| `freeze_seconds` | 是 | 暂停交易冷却 |
| `signals` | 视类型 | 信号名 → 系数 map；键名须存在于 `signals.conf` |
| `take` / `low_take` | TAKE 系 | MR/Taker 阈值 |
| `exec_mode` | 否 | 默认下单模式 |
| `stime` / `etime` / `trading_hours` | 否 | 交易时段（`trading_hours_t`） |
| `big_sig_*` | MR 系 | 大信号阈值与类型 |
| `group` | 否 | 继承：缺省字段从 `group` 所列策略名合并 |

各 `pricer_type` 另有专用字段（如 `BAR_INTERVAL` 的 `checkpoints`、`VOLUME_REVERSE` 的 `volume_thresh`），见对应 `regression_t_*_init.cpp` 内 `strategy_parser_t::require_param(...)`。

### 8.3 `strategy_parser_t`

[`strategy_parser_t`](../../utils/strategy_parser_t.h) 静态 API：

- `get_all_strategy()`、`has_param`、`get_string_param`、`get_double_param`、`get_map_param`、`get_str_vec_param` 等
- 数据源：`conf_t::get("strategy")[strategy_name]`
- 支持 **`group`** 字段做配置继承

因子定义仍在 **`signals.conf`**（Ss）；策略 **`signals`** 段只引用信号名与线性系数（见 [signal/README.md](../../signal/README.md) §6、[algorithm/README.md](../../signal/algorithm/README.md)）。

---

## 9. 测试

单测目录：**[`tests/strategy/`](../../../../tests/strategy/)**（编入 `ploutus_ut`，见 [tests/README.md](../../../../tests/README.md) — **[regression / bridge 专节](../../../../tests/README.md#regression--bridge-专节)**）。

| 文件 | 标签 / 覆盖 |
|------|-------------|
| `regression_smoke_test.cpp` | **`[regression]`×11**（含 `[smoke]`×4、`[stop]`×3、`[same_tick]`×3、`[risk]`×1）：`regression_fixture.h` + `config_fake`；构造、symbol、强信号下单、stop 条件、SAME_TICK_TAKER、Ts 零 `max_size` 拒单 |
| `order_handler_test.cpp` | `[order_handler]`：挂单、撤单、持仓更新（`td_fake` / `md_fake`） |
| `losswin_handler_test.cpp` | `[losswin]`：止盈止损链与 `order_handler_t` 协作 |
| `position_monitor_test.cpp` | PnL、滑点、commission 计算 |
| `td_fake.h` / `td_fake.cpp` | 策略测试用假 TD |

Bridge 层：**[`tests/backtest/`](../../../../tests/backtest/)**（**`[bridge]`×14**：smoke 4 + feed 5 + v3 2 + aggregate 3；其中 9 例带 `[regression]`）。

`trade_server_t` 用例在 [`trade/trade_server_test.cpp`](../../../../tests/trade/trade_server_test.cpp)（**54** 例：`[trade_server]`×43、`[self_trade]`×8、`[margin]`×8，另有 `[trade][position]`×2、`[trade][reconciliation]`×2）；策略侧下单/拒单回滚见 [`order_handler_test.cpp`](../../../../tests/strategy/order_handler_test.cpp)（`[order_handler]`×5），本地仓位账见 [`position_monitor_test.cpp`](../../../../tests/strategy/position_monitor_test.cpp)（`[strat_position]`×1）。

运行（需 `-DPLOUTUS_BUILD_TESTS=ON`，在 `build-ut/ploutus/` 或 `build/ploutus/` 下）：

```bash
ctest -R ploutus_ut -V
./ut "[regression]"       # 28（策略 19 + bridge 9）
./ut "[bridge]"           # 14
./ut "[bridge][regression][feed]"
./ut "[trade_server]"     # 43（文件内共 54 例）
./ut "[self_trade]"       # 8：按合约自成交
./ut "[margin]"           # 9：在途 / 持仓保证金
./ut "[order_handler]"    # 5：策略侧下单 / 拒单回滚
./ut "[golden]"           # 各交易模式逐笔下单与基线比对
./ut "[strat_position]"   # 1：本地仓位账
```

全量用例数见 [tests/README.md](../../../../tests/README.md)「用例规模」，以 `./ut --list-tests` 为准。

---

## 10. 示例（C++ demo）

与 Ts/Strategy 绑定的 **最小 smoke** 与 **dry-run** 专项 demo（完整回放 + 仿真成交见 `demo_historical_tick_replay` / `demo_live_trading_system`）。构建：`cmake --build build --target cpp_demos -j`；索引见 [examples/cpp/README.md](../../../examples/cpp/README.md)。

| 可执行文件 | 说明 |
|------------|------|
| [`demo_regression_construct`](../../../examples/cpp/backtest/demo_regression_construct.cpp) | 加载 conf，经 Ts+Ss 构造 `regression_t`，打印合约/参数/风控；**不** `start()`、**不** replay |
| [`demo_pricer_order_handler`](../../../examples/cpp/backtest/demo_pricer_order_handler.cpp) | `order_handler_t` 本地 `SUB_SYM` + 短回放 + `gfd_limit_order`（无 CTP、无完整 regression 逻辑） |
| [`demo_strategy_dry_run`](../../../examples/cpp/backtest/demo_strategy_dry_run.cpp) | MdReplayer → Ss → Ts → `regression_t`；Td 为 dry-run（只打 `PLC_ORD` 日志并 REJECT） |

```bash
# 1 — 构造 smoke（无需 tick 文件）
cmake --build build --target demo_regression_construct -j
./build/ploutus/demo_regression_construct

# 2 — order_handler + 订阅（需 rb20161111.new）
bash scripts/run-ploutus.sh python2 src/examples/python/backtest/generate_replay_sample.py
cmake --build build --target demo_pricer_order_handler -j
PLOUTUS_REPLAY_MAX_TICKS=50 ./build/ploutus/demo_pricer_order_handler

# 3 — 全链路 dry-run（需 tick 文件）
cmake --build build --target demo_strategy_dry_run -j
./build/ploutus/demo_strategy_dry_run
```

Pricer 层总览与其它工具类 demo → [pricer/README.md](../README.md) §7。

---

## 11. 相关文档

| 文档 / 路径 | 内容 |
|-------------|------|
| [SIGNAL_TO_ORDER.md](../../../../docs/SIGNAL_TO_ORDER.md) | **因子如何变成下单指令**（`update_signal` → `prepare_take_order` → `exec_mode` 定价 → 手数与 `PLC_ORD`） |
| [pricer/README.md](../README.md) | Pricer 层目录、Ss/Ts 连接、非 strategy 工具类 |
| [src/core/README.md](../../README.md) | 核心总览、pricer 模块索引、`fix/` 与未编入构建的源码 |
| [signal/README.md](../../signal/README.md) | Ss 架构、`signals.conf`、local `SUB_SIG` |
| [signal/algorithm/README.md](../../signal/algorithm/README.md) | 因子 `var` 算法与 `signals.conf` 字段 |
| [BACKTEST.md](../../../../docs/BACKTEST.md) | 录播、bridge 回测、`market_update` |
| [NAMING.md](../../../../docs/NAMING.md) | `*_t` / `*_i` 命名与 include 规范 |
| [src/examples/python/live/trade_server.py](../../../examples/python/live/trade_server.py) | `prc.Strategy` 最小可跑示例（`start` + `md.run`） |
| [src/python/scripts/prc.py](../../../python/scripts/prc.py) | Python API 列表 |
