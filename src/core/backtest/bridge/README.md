# 回测 Bridge（`src/core/backtest/bridge/`）

**Bridge** 在 **仿真 TD（`td_sim_i`）+ 录播行情/因子** 上驱动 [`pricer::strategy::regression_t`](../../pricer/strategy/regression_t.h)（策略执行层），产出 PnL、成交/拒单、滑点等回测统计。与仅用 `MdReplayer` + `TickDumper` 落盘不同，bridge 走完整 **Trade Server → 仿真 Td → 策略** 链路。

| 回测路径 | 典型入口 | 本目录类型 |
|----------|----------|------------|
| **A. 单次回放** | `run_factor_replay.py` / `demo_historical_tick_replay` | 外部真实 `signal_server_t` + **`regressionv3_t`** / `prc.Strategy`（无自带录播循环） |
| **B. 两阶段 bridge** | `dump_market_update.py` → `RegressionFast` | **`regression_fast_t`** 读 `*.market_update` |
| 仅 tick、无预录因子 | `demo_bridge_marketdata` | **`bridge_marketdata_t`** 读 `*.new` |

Python 封装：[`backtest.py`](../../../python/scripts/backtest.py)（`RegressionFast`、`BridgeMarketdata`、`Regression`），经 `libc_mod.so` 调用本目录 C++ 类型。完整两阶段流程见 [BACKTEST.md](../../../../docs/BACKTEST.md)（勿在本文件重复）；策略 `recv` 与 `pricer_type` 语义见 [pricer/strategy/README.md](../../pricer/strategy/README.md)。

命名空间：`ploutus::bridge`。头文件经 [`include/ploutus/backtest/`](../../../../include/ploutus/backtest/) symlink 发布，写法 `#include <ploutus/backtest/bridge/...>`。

> **命名注意：** 本目录的 `bridge::regression_host_t`（原名 `bridge::regression_t`，和策略类同名，已改名）是 **回测包装/单测喂数器**，与 `ploutus::pricer::strategy::regression_t`（主策略类）不同；后者由 bridge 各变体经 `new_strategy` 实例化。

---

## 1. 在整体架构中的位置

```
录播文件
  ├─ *.new（纯 tick）           → bridge_marketdata_t
  └─ *.market_update（tick+因子）→ regression_fast_t（路径 B 主实现）

bridge 使用内嵌回放源或外部 Signal Server（regressionv3_t / 路径 A）
    ↓ SUB_SYM / SUB_SIG（is_local=true）
pricer::strategy::regression_t
    ↓ PLC_ORD / ABT_ORD
trade_server_t::new_trade_server(td_sim, true)
    ↓
td_sim_i（TdMarket / TdPats）
    ↓ PUB_MKT 驱动撮合
process_orders() → ORD_STS 回策略
```

| 对比 | bridge | 实盘 / 单次回放 |
|------|--------|-----------------|
| TD | **`td_sim_i`**（`simulator.TdMarket` / `TdPats`） | 柜台 `td_exchange` 或 `TdRander` |
| Signal Server | 内嵌回放源或注入的 `sender_i` | `mkt.Ss(md)` 实时算因子 |
| 策略 | 同一套 `regression_t::new_strategy` | `prc.Strategy(name, day, ts, ss)` |

---

## 2. 目录与文件

```
src/core/backtest/bridge/
├── bridge_t.h / bridge_t.cpp           # 抽象基类：多策略容器、PnL/成交统计聚合
├── bridge_market_data_t.*              # 类 bridge_marketdata_t：纯 market_data 二进制录播 + 多策略
├── regression_t.*                      # 单测/联调：手动 feed 序列化 msg
├── regression_fast_t.*                 # market_update 录播 + 单策略（路径 B）
└── regression_v3_t.*                   # 类 regressionv3_t：外部 Signal Server + 单策略（路径 A / Python Regression）
```

| 录播格式 | 使用方 | 说明 |
|----------|--------|------|
| 长度前缀 + `market_data_t` protobuf | `bridge_marketdata_t` | 仅 tick，无预计算因子（`*.new`） |
| 长度前缀 + `market_update_t` protobuf | `regression_fast_t` | 每条含 `market_data` + `signals[]`（`SignalDumper` 产出） |

---

## 3. 核心类型

| 类 | 继承 / 形态 | 职责 |
|----|-------------|------|
| `bridge_t` | 抽象基类 | 持有 `td_sim_i` 与 `vector<shared_ptr<strategy::regression_t>>`；`get_total_pnl()`、`get_*_order()` 等汇总策略与 **TD** 统计 |
| `bridge_marketdata_t` | `public bridge_t` | 内嵌 `tick_replay_feed_t` 读 tick 文件，支持多策略消费同一份录播 |
| `regression_fast_t` | 独立类 | 内嵌 `market_update_replay_t` 读并缓存 `market_update`，可重复运行单策略以扫描参数 |
| `regressionv3_t` | 独立类 | 构造时注入**外部** `sender_i`（真实 Signal Server）；`new_strategy` + 统计查询，**无**自带录播 `run()`（由 `MdReplayer` 等外部驱动） |
| `bridge::regression_host_t` | 独立类 | `feed()` 注入行情、因子和订单回报，`take_serialized_order()` 取出并清空最近一笔下单请求 |

### 3.1 `regression_fast_t` vs `regressionv3_t`

| | `regression_fast_t` | `regressionv3_t` |
|--|---------------------|------------------|
| 因子来源 | 录播文件内嵌 `signals[]` | 外部 Signal Server 实时或回放时计算 |
| 行情驱动 | 类内 `run()` 读 `*.market_update` | 调用方循环 `md.run()` 等 |
| Python | `RegressionFast` | `Regression`（路径 A 常与 `run_factor_replay` 同用） |
| C++ demo | `demo_market_update_backtest` | `demo_historical_tick_replay`（直接用 `regression_t`，非 v3 类） |

各变体创建策略的固定模式（见 `bridge_marketdata_t.cpp`、`regression_fast_t.cpp`、`regression_v3_t.cpp`）：

```cpp
auto strategy = ploutus::pricer::strategy::regression_t::new_strategy(
    strategy_name, trading_day,
    trade_server_t::new_trade_server(simulated_td, /*allow_close_today=*/true),
    replay_feed);
strategy->start();
```

`trade_server_t` 同时实现 `sender_i` / `receptor_i`，将策略 `order_handler_t` 与仿真 TD 衔接（详见 [`trade/server/trade_server_t.*`](../../trade/server/trade_server_t.h)）。

---

## 4. 消息与事件流

统一走 [`protobuf::msg_t`](../../protobuf/msg_t.h) + `sender_i::send` / `receptor_i::recv`（与全库一致）。

### 4.1 `regression_fast_t`（典型批量回测）

```mermaid
sequenceDiagram
    participant File as market_update 文件
    participant SS as market_update_replay_t
    participant Strat as strategy::regression_t
    participant Ts as Trade Server（trade_server_t）
    participant Td as td_sim_i

    Strat->>SS: SUB_SYM / SUB_SIG (is_local)
    SS->>SS: 维护 name2md_ / name2signal_
    loop 每条 market_update
        File->>SS: 解析 md + signals
        alt 订阅合约有 tick 更新
            SS->>Td: recv(PUB_MKT)
            SS->>Strat: recv(PUB_MKT)
        end
        alt 订阅因子有更新
            SS->>Strat: recv(PUB_SIG)
        end
        Td->>Td: process_orders()
        Td-->>Ts: ORD_STS
        Ts-->>Strat: ORD_STS（经 order_handler 链）
    end
```

要点：

- **本地订阅语义**与 [signal/README.md](../../signal/README.md) 一致：`PUB_MKT` / `PUB_SIG` 常为空载荷通知，策略从回放源维护的快照读取数据。
- 每个 tick 末尾调用 **`td_->process_orders()`**，仿真 TD 按最新盘口撮合挂单。
- `regression_fast_t::run` 首次读取文件时填充 `cached_updates_`。再次运行时重置仿真柜台和策略，再从缓存回放。

### 4.2 `bridge_marketdata_t`

- `tick_replay_feed_t` 继承 `md_monitor_t`，按合约维护 receptor 列表。
- 读入 tick 后，对订阅该合约的策略 receptor 广播 `PUB_MKT`，再 `process_orders()`。
- 适合**无预计算因子**、仅验证行情驱动逻辑或多策略并行。

### 4.3 `bridge::regression_host_t`（单测喂数）

| `feed` 类型 | 行为 |
|-------------|------|
| `PUB_MKT` | 反序列化 `market_data_t`，更新行情快照并通知策略 |
| `PUB_SIG` | 更新 `injected_market_feed_t` 的信号快照（含 `more` 链），再通知策略 |
| `ORD_STS` | 反序列化 `order_result_t` 并交给策略处理 |

内嵌 `simulated_order_gateway_t` 收到 `PLC_ORD` 时发 `ORD_STS/NEW` 并缓存序列化订单。`IOC` 单在同次调用中发 `ACCEPT` 和 `FILLED`，`GFD` 单在行情驱动策略后通过 `fill_pending_orders()` 撮合。调用方通过 `take_serialized_order()`（或 `spit()`）取出最近一笔订单。

---

## 5. 与 strategy / trade_server / Python 的关系

| 层次 | 模块 | bridge 中的角色 |
|------|------|-----------------|
| 策略 | [`pricer/strategy/regression_t`](../../pricer/strategy/) | 被 `new_strategy` 实例化；逻辑与实盘相同 |
| 交易 | [`trade/server/trade_server_t`](../../trade/server/trade_server_t.h) | `new_trade_server(td_sim, true)` 注册策略、转发下单/回报 |
| 仿真 | [`exchange/td_sim_i`](../exchange/td_sim_i.h) | 接收 `PUB_MKT`、撮合、`process_orders()`；统计拒单/成交 |
| 信号 | [`signal/signal_server_t`](../../signal/) | `regressionv3_t` 注入真实 Signal Server，其他回测路径从内嵌回放源取数据 |

**Python 绑定**（[`src/python/backtest.cpp`](../../../python/backtest.cpp) → [`backtest.py`](../../../python/scripts/backtest.py)）：

| Python 类 | C++ 类型 | 说明 |
|-----------|----------|------|
| `RegressionFast(inputfile, day, td)` | `regression_fast_t` | 路径 B 主 API；`run(strategy)`、`get_stat()`、`get_signal()` |
| `BridgeMarketdata(inputfile, day, td)` | `bridge_marketdata_t` | 纯 tick；继承 `Bridge` 基类；`add_strategy` + `run()` |
| `Regression(name, day, td, ss)` | `regressionv3_t` | 外部 Signal Server；仅统计查询，录播由脚本驱动 |
| `Bridge` | `bridge_t` | **仅** `BridgeMarketdata` 使用；`get_stat()` 等 |

`bridge::regression_host_t` **未**暴露给 Python；C++ 单测与 `demo_bridge_regression_feed` 使用。

---

## 6. 构建

本目录全部 `.cpp` 编入回测库 **`ploutus_backtest`**（[`src/core/CMakeLists.txt`](../../CMakeLists.txt)；链它会带上 `ploutus_core`）：

```
backtest/bridge/bridge_t.cpp
backtest/bridge/bridge_marketdata_t.cpp
backtest/bridge/regression_host_t.cpp
backtest/bridge/regression_v3_t.cpp
backtest/bridge/regression_fast_t.cpp
```

| 产物 | 说明 |
|------|------|
| `libc_mod.so` | `src/python/backtest.cpp` 导出 bridge 符号 |
| `cpp_demos`（**37** 个 `demo_*` 源文件） | 含 `demo_bridge_marketdata`、`demo_bridge_regression_feed`、`demo_market_update_backtest`；见 [src/examples/cpp/README.md](../../../examples/cpp/README.md) |

回测常用：

```bash
bash scripts/build-replay.sh          # 核心 + CTP，默认 OFF ZMQ/AMQP；开启 C++ 示例
cmake --build build --target cpp_demos -j   # 或单个 demo_* 目标
```

依赖与仓库默认一致：**vendored thirdparty**（protobuf 2.6.1、simdjson 5.4.1 等；`build-centos7.sh` 自动 `fetch-vendor` 缺失树，见根 [README.md](../../../../README.md) § 依赖说明）。C++ demo 链接 `ploutus_backtest`（带上 `ploutus_core`）+ `protobuf::libprotobuf`。

单测库：`bash scripts/build-ut.sh` → `build-ut/ploutus/ut`（见 [tests/README.md](../../../../tests/README.md)）。

---

## 7. 使用示例

### Python（推荐路径 B：`RegressionFast`）

```python
from ploutus import conf, simulator, backtest

conf.add("strategy", ".../strategy.conf")
# symbol_list.conf、signals.conf、risk.conf 等同实盘

td = simulator.TdMarket()   # 或 TdPats；须为 td_sim_i，勿用连柜台的 mkt.Td
rf = backtest.RegressionFast("path/to/day.market_update", "20170103", td)
count = rf.run("my_strategy_name")
pnl, filled, rejected, filled_qty, cancel_qty, lastupdate, slippage = rf.get_stat()
pos_sig, neg_sig = rf.get_signal()
```

两阶段流程（dump → backtest）：[BACKTEST.md](../../../../docs/BACKTEST.md)、`src/examples/python/backtest/run_factor_backtest.py`。

### C++（bridge 相关 demo）

| 可执行文件 | 对应类型 |
|------------|----------|
| `demo_market_update_backtest` | `regression_fast_t` |
| `demo_bridge_marketdata` | `bridge_marketdata_t` + `td_pats_t` |
| `demo_bridge_regression_feed` | `bridge::regression_host_t::feed` |

```bash
bash scripts/build-replay.sh
cmake --build build --target demo_bridge_marketdata demo_bridge_regression_feed demo_market_update_backtest -j

# 纯 tick（需 *.new，可先 generate_replay_sample.py）
build/ploutus/demo_bridge_marketdata

# 手工 feed（无录播文件）
build/ploutus/demo_bridge_regression_feed

# market_update（需先 dump_market_update.py）
bash scripts/run-ploutus.sh python2 src/examples/python/backtest/dump_market_update.py
build/ploutus/demo_market_update_backtest
```

更多环境变量与 **37** 个 demo 索引：[src/examples/cpp/README.md](../../../examples/cpp/README.md)。

### C++（单测：`bridge::regression_host_t`）

```cpp
#include "backtest/bridge/regression_host_t.h"
using ploutus::bridge::regression_host_t;
using ploutus::protobuf::msg_t;

regression_t bridge("regression.smoke");
bridge.feed(msg_t::PUB_SIG, serialized_signal);
bridge.feed(msg_t::PUB_MKT, serialized_md);
// bridge.take_serialized_order() 取出最近一笔 place_order 序列化结果。
double pnl = bridge.get_pnl();
```

---

## 8. 测试与相关文档

| 文件 | 例数 | 标签 |
|------|------|------|
| [`bridge_regression_smoke_test.cpp`](../../../../tests/backtest/bridge_regression_smoke_test.cpp) | 4 | `[bridge][regression][smoke]` / `[bridge][regression]` |
| [`bridge_regression_feed_test.cpp`](../../../../tests/backtest/bridge_regression_feed_test.cpp) | 5 | `[bridge][regression][feed]` |
| [`bridge_regressionv3_smoke_test.cpp`](../../../../tests/backtest/bridge_regressionv3_smoke_test.cpp) | 2 | `[bridge][regressionv3][smoke]` |
| [`bridge_t_aggregate_test.cpp`](../../../../tests/backtest/bridge_t_aggregate_test.cpp) | 3 | `[bridge][aggregate]` |

**合计 `[bridge]`×14**。权威说明：[tests/README.md](../../../../tests/README.md)（`build-ut`、`ploutus_ut` 用例清单、Catch2 标签专节）。

| 资源 | 说明 |
|------|------|
| [`tests/README.md`](../../../../tests/README.md) | `./ut "[bridge]"`（14 例）；`./ut "[regression]"`（策略 19 + bridge 9 = 28） |
| [BACKTEST.md](../../../../docs/BACKTEST.md) | 路径 A/B、录播格式、`RegressionFast` 工作流（权威，勿复制全文） |
| [MODULES.md](../../../../docs/MODULES.md) | 模块术语表 |
| [LEARNING.md — Phase 5](../../../../docs/LEARNING.md#phase-5bridge--回测) | bridge 阅读顺序与动手练习 |
| [LEARNING.md — Phase 6](../../../../docs/LEARNING.md#phase-6单测与扩展) | 单测与 `build-ut` |
| [src/examples/README.md](../../../examples/README.md) | Python/C++ 示例总索引 |
| [src/examples/cpp/README.md](../../../examples/cpp/README.md) | **37** 个 `demo_*` 对照表（含 bridge 三例） |
| [signal/README.md](../../signal/README.md) | Signal Server 本地订阅、`PUB_SIG` 脉冲语义 |
| [signal/algorithm/README.md](../../signal/algorithm/README.md) | 因子 `var` 算法（bridge 路径 B 预录因子） |
| [pricer/strategy/README.md](../../pricer/strategy/README.md) | `regression_t` 策略架构 |
| [src/core/README.md](../../README.md) | ploutus 核心总览（`bridge/` 节） |
| [CONTRIBUTING.md](../../../../docs/CONTRIBUTING.md) | Minimal / Replay 构建选项 |

**单测覆盖：** 构造与初始 PnL、`feed`/`spit`/`ORD_STS`、弱信号与链式 `signal.more`、`regressionv3_t` 统计委托、`bridge_t` PnL/lastupdate 聚合（与 signal 侧 `ss_test` 等互补，非重复）。

```bash
cd build-ut/ploutus && ./ut "[bridge]"              # 14：smoke 4 + feed 5 + v3 2 + aggregate 3
./ut "[bridge][regression][feed]"   # feed 专项 5 例
./ut "[bridge][regressionv3]"       # v3 2 例
./ut "[bridge][aggregate]"          # bridge_t 聚合 3 例
./ut "[regression]"                 # 策略 19 + bridge 9 = 28
```

---

## 9. 选型建议

| 场景 | 选用 |
|------|------|
| 批量参数扫描、已有 `*.market_update` | `regression_fast_t` / `RegressionFast` |
| 仅 tick、无因子或测多策略 | `bridge_marketdata_t` / `BridgeMarketdata` |
| 实时 Signal Server 算因子 + 单次回放（路径 A） | `regressionv3_t` / `Regression` 或 `prc.Strategy` |
| C++ 单测、mock 消息 | `bridge::regression_host_t` + `feed()` |

仿真 TD 必须使用 **`simulator.TdMarket` / `TdPats`**（实现 `td_sim_i`），不要用连柜台的 `mkt.Td` 或仅路由用的 `mkt.TdRander`。
