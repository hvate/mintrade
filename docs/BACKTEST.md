# 带因子的完整回测指南（BACKTEST）

> **本文件是带因子回测（路径 A/B、配置对齐、C++ demo 对照）的权威说明。** bridge C++ 内部见 [bridge/README.md](../src/core/backtest/bridge/README.md)；示例脚本索引见 [examples/README.md](../src/examples/README.md)。

带 Signal Server 因子的策略回测实操指南（路径 A/B、配置对齐、C++ demo）。全链路七阶段与实盘差异见 [E2E_PIPELINE.md](E2E_PIPELINE.md)；模块术语见 [MODULES.md](MODULES.md)。

---

## 1. 两条路径对比

| 路径 | 典型脚本 | 输入 | 产出 |
|------|----------|------|------|
| **A. 单次回放回测** | `run_factor_replay.py` | tick 录播（`*.new`） | Ss **实时算因子** + Ts + `prc.Strategy`；`show_pnl()` |
| **B. 两阶段 bridge** | `dump_market_update.py` → `run_factor_backtest.py` | 阶段 1：tick；阶段 2：`*.market_update` | `RegressionFast`：PnL、成交/拒单、滑点 |
| 仅 tick 落盘（非策略回测） | `replay.py` | tick | `TickDumper` + journal，**无策略 PnL** |

**不要混淆：**

- `MdReplayer` + `TickDumper` 只做行情落盘，不算策略回测。
- `RegressionFast` 需要 **`market_update_t` 录播**（tick + 因子），不能直接用纯 tick 文件。
- bridge 使用 **`simulator.TdMarket` / `TdPats`**（`td_sim_i`），不要用连柜台的 `mkt.Td` 或仅用于 Ts 的 `mkt.TdRander`。

---

## 2. 架构（带因子）

**路径 A**：`*.new` tick → `MdReplayer` → Ss **实时算因子** → Ts + 仿真 Td → `regression_t`（`strategy_info.conf` 阈值）。**路径 B**：Ss + `SignalDumper` → `*.market_update`（tick + `signals[]`）→ `RegressionFast`（bridge + `td_sim_i`）。

C++：`src/core/signal/`、`pricer/strategy/`、`bridge/regression_fast_t`、`signal_dumper_t`；Python：`mkt.Ss`、`prc.Strategy`、`prc.SignalDumper`、`backtest.RegressionFast`。Signal Server 细节见 [signal/README.md](../src/core/signal/README.md)；bridge 内部见 [bridge/README.md](../src/core/backtest/bridge/README.md)。

---

## 3. 环境与构建

> **权威说明**：[scripts/README.md](../scripts/README.md)（`bootstrap-centos7.sh`、`build-replay.sh` / `build-centos7.sh`、`run-ploutus.sh`）。

回测推荐 **`bash scripts/build-replay.sh`**（核心 + CTP + C++ demo，无 ZMQ/AMQP）。运行示例一律经 **`bash scripts/run-ploutus.sh python2 …`**。可选：`cd build && python2 setup.py install --force`。

---

## 4. C++ 示例（与 Python 路径等价）

构建与 **`run-cpp-demos.sh`** 见 [scripts/README.md](../scripts/README.md)。**全部 37 个 `demo_*` 对照表、环境变量与中间件 demo** 见 **[src/examples/cpp/README.md](../src/examples/cpp/README.md)**（C++ demo 权威索引）。

回测相关三件套（路径 A/B）：

| 可执行文件 | 对应 Python |
|------------|-------------|
| `demo_historical_tick_replay` | `run_factor_replay.py` |
| `demo_market_update_backtest` | `run_factor_backtest.py` |
| `demo_dump_market_update` | `dump_market_update.py` |

环境变量与 Python 相同：`PLOUTUS_CONFIG_DIR`、`PLOUTUS_REPLAY_DIR` 等。

### C++ 实盘骨架 Demo（`demo_live_trading_system`）

**用途**：展示实盘交易系统的四条主线——**因子（Ss）**、**策略执行（Ts + regression）**、**持仓监控**、**PnL 统计**——用录播 tick 驱动，便于本地无柜台联调。

**链路**（与路径 A 相同，输出更完整）：

```
*.new tick
  → MdReplayer          ← 演示用；实盘换 CTP / AMQP / ZMQ 的 Md
  → Signal Server       ← multithread=false
  → Trade Server + TdRander | TdMarket
  → regression.smoke
  → show_status / show_position / show_pnl
```

```bash
bash scripts/build-replay.sh
export PLOUTUS_REPLAY_DIR=src/examples/python/replayed_futures
build/bin/demo_live_trading_system
```

| 变量 | 默认 | 说明 |
|------|------|------|
| `PLOUTUS_TD_SIM` | `rander` | `rander` = `TdRander`；`market` = `TdMarket`（需 tick 定价） |
| `PLOUTUS_TD_PASS_RATE` | `1.0` | `TdRander` 放行率（其余随机撤单）；C++ `demo_historical_tick_replay` 里放行的单按盘口撮合，Python `mkt.TdRander` 放行即成交 |
| `PLOUTUS_SLIPPAGE` | `0.0` | `TdMarket` 滑点（tick 数） |

实盘替换：仅将 `md_replayer_t` 换为交易所 `Md` 适配器；`Ss` / `Ts` / `regression_t::new_strategy` 组装不变。仿真 Td 换为真实 `Td` 连柜台。

各组件登记到运行时 `engine_t`：回放结束后先 `ts->wait_idle()` 等 Ts 处理完排队的单和回报（汇总才完整），退出前 `engine.shutdown()` 按 策略 → Md → Ss → Ts → Td 关停并 join 线程，见 [runtime/README.md](../src/core/runtime/README.md)。

---

## 5. 路径 A：单次回放回测（推荐入门）

**适用**：有 tick 录播，希望在回放时 **由 Ss 实时计算因子** 并驱动 regression，无需先录制 `market_update`。

```bash
bash scripts/run-ploutus.sh python2 src/examples/python/backtest/run_factor_replay.py
```

脚本行为：

1. 加载 `signals.conf`、`symbol_list.conf`、`strategy_info.conf`、`risk.conf`。
2. 若缺少 tick，自动生成 **`replayed_futures/rb20161111.new`**（合约 **rb1705**，与 `symbol_list.conf` 一致）。
3. 组装：`TdRander` → `Ts`；`MdReplayer` → `Ss(multithread=False)` → `prc.Strategy(regression.smoke, ...)`。
4. `strat.start()` + `md.run()`，最后 `show_pnl()` / `show_position()`。

默认策略名：`regression.smoke`（因子阈值见 `strategy_info.conf`）。

**说明**：仓库内 **200 条小样** 信号较弱，可能 **0 成交**；日志中若出现 `bigsig_update`、`signal_value` 即表示因子链路已通。实盘级回测请换 **真实 tick** 并调整策略阈值。

---

## 6. 路径 B：两阶段 bridge 回测

### 5.1 阶段 1 — 录制 market_update（tick + 因子）

```bash
bash scripts/run-ploutus.sh python2 src/examples/python/backtest/dump_market_update.py
```

默认输出：`src/examples/python/replayed_futures/20161111.market_update`。

内部链路：`MdReplayer` → `Ss(multithread=False)` → `prc.SignalDumper`（订阅 `signals.conf` 中全部合法因子）→ 按 tick 推进写入 **长度前缀 + `market_update_t` protobuf**（与 C++ `storage_t::append` 一致）。

验收：终端显示 `market_update bytes` > 0；`print_stat` 中 `contract` 条数 > 0。

### 5.2 阶段 2 — RegressionFast

```bash
bash scripts/run-ploutus.sh python2 src/examples/python/backtest/run_factor_backtest.py
```

默认读取上一步的 `20161111.market_update`，使用 `simulator.TdMarket` + `backtest.RegressionFast.run("regression.smoke")`，打印 PnL、成交/拒单、滑点等。

**说明**：小样数据上可能因仿真风控（如 `max_net_size`）拒单导致 PnL=0；换真实 `market_update` 并检查 `risk.conf` 与策略配置。

---

## 7. 配置文件（必须对齐）

> **权威说明**：[CONFIG.md](CONFIG.md)（四类 conf 字段、加载方式、实盘与回测共用）。下文保留回测上下文与对齐清单。

四份 JSON 配置文件必须 **交叉引用一致**，否则 Ss 无法算因子、策略无法订阅、或 Trade Server 拒单。示例目录：[`src/examples/python/`](../src/examples/python/)。

| 文件 | 作用 |
|------|------|
| [`signals.conf`](../config/signals.conf) | 因子定义（`rb_bv_DIFF_LINEAR_SHIFT_1s`、`rb_tv_TYPE_5s` 等） |
| [`symbol_list.conf`](../config/symbol_list.conf) | 品种 port → 合约（如 `rb` → `rb1705`） |
| [`strategy_info.conf`](../config/strategy_info.conf) | 策略参数、**signals 系数与阈值**、`trading_hours` |
| [`risk.conf`](../config/risk.conf) | 风控、保证金、`max_size` / `max_net_size` |

加载方式（示例脚本中）：

```python
conf.add("signal", ploutus_env.config_path("signals.conf"))
conf.add("symbol", ploutus_env.config_path("symbol_list.conf"))
conf.add("strategy", ploutus_env.config_path("strategy_info.conf"))
conf.add("risk", ploutus_env.config_path("risk.conf"))
```

### 跨文件依赖关系

```mermaid
flowchart TB
    tick["tick 录播\nmarket_data.contract"]
    sl["symbol_list.conf\nport → contract / ticksize / multiplier"]
    sig["signals.conf\nsignal_name → port + var/calc/..."]
    strat["strategy_info.conf\ntrade_symbol + signals 系数"]
    risk["risk.conf\nmax_size / margin（按 port）"]

    tick -->|"contract 必须一致"| sl
    sig -->|"port 查 contract"| sl
    strat -->|"trade_symbol → port"| sl
    strat -->|"signals 键名"| sig
    risk -->|"port → contract"| sl
```

要点：

- **tick 录播** 中每条 `market_data.contract` 须与 `symbol_list.conf` 中对应 port 的 `contract` 一致（示例为 `rb1705`）。旧小样 `cu1701` 无法驱动 `rb` 系因子。
- **signals.conf** 中每个因子的 `port` 须在 `symbol_list.conf` 中有对应条目。
- **strategy_info.conf** 中 `signals` 对象的 **键名** 须与 `signals.conf` 顶层键完全一致；`trade_symbol` 须为 `symbol_list.conf` 中的 port 名。
- **risk.conf** 中 `max_size`、`max_net_size`、`margin` 等 map 的键为 port 名，运行时经 `symbol_parser_t::get_contract` 转为合约。

---

### 7.1 signals.conf

JSON **对象**：顶层 **键 = 因子名**（全局唯一，策略 `signals` 引用同名键）。解析器：`signal_parser_t`（[`src/core/utils/signal_parser_t.cpp`](../src/core/utils/signal_parser_t.cpp)）。

| 字段 | 必填 | 说明 |
|------|------|------|
| `port` | 是 | 品种 port，须在 `symbol_list.conf` 中存在；Ss 据此订阅对应 `contract` 行情 |
| `var` | 是 | 因子类型，见下表 |
| `len` | 否 | 窗口长度（秒或 bar 数，依算法而定）；`has_len` 为 false 时用算法默认值 |
| `calc` | 否 | 计算方式，如 `DIFF`、`TYPE` |
| `pwr` | 否 | 幂变换，如 `LINEAR` |
| `mode` | 否 | 模式，如 `SHIFT` |
| `field` | 否 | 行情字段选择（部分 var 使用） |
| `dep` | 否 | 依赖的 **port**（跨品种因子）；须同样在 `symbol_list.conf` 中有 contract |
| `beta` | 否 | 回归/组合系数（算法内部用） |
| `std` | 否 | 标准差相关参数（uint64） |

**合法 `var` 值**（`signal_parser_t::is_valid`）：`bv`、`rel`、`return`、`tv`、`vi`、`wd`、`dv`、`ov`、`do`、`ts`、`bd`、`bo`。

> **注意**：示例中的 `name`、`type` 字段 **仅供文档阅读**，`signal_parser_t` **不读取**；因子名以 JSON 顶层键为准。

因子算法细节见 [signal/README.md](../src/core/signal/README.md)（架构）、[algorithm/README.md](../src/core/signal/algorithm/README.md)（12 种 `var`）。

**示例**（[`signals.conf`](../config/signals.conf)）：

```json
{
    "rb_bv_DIFF_LINEAR_SHIFT_1s": {
        "pwr": "LINEAR", "name": "rb_bv_DIFF_LINEAR_SHIFT_1s",
        "len": 1, "mode": "SHIFT", "var": "bv", "calc": "DIFF",
        "type": "src", "port": "rb"
    },
    "rb_tv_TYPE_5s": {
        "name": "rb_tv_TYPE_5s", "len": 5, "var": "tv",
        "calc": "TYPE", "type": "src", "port": "rb"
    }
}
```

---

### 7.2 symbol_list.conf

JSON **对象**：顶层 **键 = port 名**（如 `rb`），与 `signals.conf` 的 `port`、`strategy_info.conf` 的 `trade_symbol`、以及 `risk.conf` 中 map 的键对应。解析器：`symbol_parser_t`。

| 字段 | 必填 | 说明 |
|------|------|------|
| `symbol` | 否 | 品种代码（通常与 port 相同） |
| `contract` | 是* | 当前交易合约，如 `rb1705`；`has_contract` 校验依赖此字段 |
| `ticksize` | 是 | 最小变动价位（元） |
| `multiplier` | 是 | 合约乘数 |
| `commission` | 是 | 手续费率 |
| `mode` | 是 | 手续费模式，如 `percentage` |
| `max_price` | 否 | 涨停价；缺省为 NaN |
| `min_price` | 否 | 跌停价；缺省为 NaN |

**被谁使用**：

- **signal_parser**：`port` → `get_contract(port)`，决定 Ss 订阅哪张合约；
- **regression 策略**：`trade_symbol` → contract / ticksize / multiplier / soft_alert·hard_alert 换算；
- **order_ledger_t**：`risk.conf` 中 port → contract，查保证金率与持仓上限（Ts 规则链消费其快照）。

**示例**（[`symbol_list.conf`](../config/symbol_list.conf)）：

```json
{
    "rb": {
        "symbol": "rb",
        "contract": "rb1705",
        "ticksize": 1,
        "multiplier": 10,
        "commission": 0.0001,
        "mode": "percentage"
    }
}
```

---

### 7.3 strategy_info.conf

JSON **对象**：顶层 **键 = 策略名**（如 `regression.smoke`），传给 `prc.Strategy(name, ...)` 或 `RegressionFast.run(name)`。加载路径：`conf.add("strategy", ...)` → `strategy_parser_t` → `regression_t::init()`（[`regression_t_initialization.cpp`](../src/core/pricer/strategy/regression_t_initialization.cpp)）。

> **完整示例**：`regression.smoke` 含路径 A/B 所需的全部字段。**`rb.1`、`rb.test`** 仅为最小 stub（缺 `model_type`、`trading_hours`、`big_sig_*` 等），不可直接作为生产配置参考。

#### 字段表（NEXT_TICK_MR / `regression.smoke`）

| 字段 | 必填 | 说明 |
|------|------|------|
| `pricer_type` | 是 | 定价/逻辑类型，见下表 |
| `trade_symbol` | 是 | `symbol_list.conf` 中的 **port 名**（非 contract） |
| `size` | 是 | 报单手数（lot） |
| `exec_mode` | 是 | 报单类型：`GFD_LIMIT`、`LIMIT`、`AG_LIMIT`、`MARKET` |
| `signals` | 是* | 对象：`signal_name → 系数`；键须存在于 `signals.conf`；`*` 当 `use_signal=true` 时必填 |
| `take` | 是* | take 模型：加权信号 **上阈值**（与 `low_take` 配合） |
| `low_take` | 是* | take 模型：加权信号 **下阈值** |
| `model_type` | 是* | 信号模型，目前用 `delta`（`*` 当 `use_signal=true` 时必填） |
| `big_sig_pos` | 是* | 大信号正阈值；`big_sig_type=fixed` 时为绝对阈值，`max_open` 时为乘数 |
| `big_sig_neg` | 是* | 大信号负阈值（同上） |
| `big_sig_type` | 是* | `fixed`（固定阈值）或 `max_open`（用开盘样本估计，需 `signal_sample_size`） |
| `max_loss` | 是 | 已实现最大亏损；**实际值** = 配置值 × `ticksize` × `multiplier` × `size` |
| `unrealized_max_loss` | 是 | 未实现最大亏损；缩放方式同上 |
| `freeze_seconds` | 是 | 触发亏损暂停后的冻结秒数 |
| `soft_alert` | 是 | 软告警距离（**tick 数**），运行时 × `ticksize` 得价格距离 |
| `hard_alert` | 是 | 硬告警距离（**tick 数**），同上 |
| `stime` | 是 | 日盘起始时间，如 `"09:00:00"` |
| `etime` | 是 | 日盘结束时间，如 `"15:00:00"` |
| `trading_hours` | 是 | 字符串数组，各段 `"HH:MM-HH:MM"`，供 `trading_hours_t` 判定 tick 是否在交易时段 |
| `force_flat_seconds` | 否 | 收盘前强制平仓提前秒数 |
| `force_flat_times` | 否 | 指定强制平仓时刻列表：从该时刻前 `force_flat_seconds` 秒起只平不开，直到该时刻所在交易段收盘；缺省则在各 `trading_hours` 段结束前 `force_flat_seconds` 秒平仓 |
| `max_md_delay_ms` | 否 | 行情过期保护阈值（毫秒），见 [CONFIG.md](CONFIG.md)；回测数据的本地时间戳若不可信，不要配 |
| `signal_time` | 否 | `"exchange"`（默认）或其他；控制信号时间戳来源 |
| `late_exec` | 否 | take 模型延迟执行（纳秒级 sleep，默认 `450`） |
| `has_max_min` | 否 | 为 true 时启用涨跌停价逻辑（需 `symbol_list` 提供 max/min_price） |
| `signal_sample_size` | 否 | `big_sig_type=max_open` 时，用于估计大信号阈值的样本数 |
| `big_sig_valid_check` | 否 | 大信号有效性检查参数（uint64，默认 0） |

#### `pricer_type` 主要取值

| 值 | 说明 |
|----|------|
| `NEXT_TICK_MR` | **路径 A/B 默认**；下一 tick 均值回归 + take 模型 + 大信号 |
| `NEXT_TICK_MR_BIG_SIG` | 同上，大信号逻辑变体 |
| `EARLY_NEXT_TICK_MR` | 提前版 NEXT_TICK_MR |
| `SAME_TICK_PATS` | 同 tick PATS |
| `SAME_TICK_TAKER` | 同 tick taker + take 模型 |
| `NEXT_TICK_SWING` | swing 模型（需 `stop_loss`、`take_profit`） |
| `NEXT_TICK_TOP` | TOP 系列（名称含 `NEXT_TICK_TOP`） |
| `BAR_INTERVAL` | bar 间隔策略 |
| `VOLUME_BAR` | 成交量 bar |
| `VOLUME_REVERSE` | 成交量反转 |
| `BAR_TOP` | bar top（需 `bar_size`） |
| `DAILY_PLAIN` | 日频 plain（不用 signal） |
| `INTRADAY_VOLUME` | 日内成交量（不用 signal） |

#### 信号流（NEXT_TICK_MR）

```
Ss 按 signals.conf 计算各因子
    → regression 订阅 signals 键，读实时因子值
    → 加权求和：signal_value = Σ (coeff_i × factor_i)
    → 与 take / low_take 比较 → 决定是否 take 方向
    → 与 big_sig_pos / big_sig_neg 比较 → 大信号事件
    → 结合 trading_hours、风控、exec_mode → 报单
```

`regression.smoke` 中 `signals` 系数示例：

```json
"signals": {
    "rb_bv_DIFF_LINEAR_SHIFT_1s": 0.5,
    "rb_tv_TYPE_5s": 0.3
}
```

**完整 `regression.smoke` 示例**（[`strategy_info.conf`](../config/strategy_info.conf)）：

```json
{
    "regression.smoke": {
        "pricer_type": "NEXT_TICK_MR",
        "trade_symbol": "rb",
        "size": 1,
        "max_loss": 3000.0,
        "unrealized_max_loss": 1000.0,
        "freeze_seconds": 300,
        "take": 0.8,
        "low_take": 0.4,
        "model_type": "delta",
        "big_sig_pos": 1.0,
        "big_sig_neg": -1.0,
        "big_sig_type": "fixed",
        "stime": "09:00:00",
        "etime": "15:00:00",
        "trading_hours": ["09:00-10:15", "10:15-10:30", "13:30-15:00"],
        "exec_mode": "GFD_LIMIT",
        "soft_alert": 10,
        "hard_alert": 5,
        "signals": {
            "rb_bv_DIFF_LINEAR_SHIFT_1s": 0.5,
            "rb_tv_TYPE_5s": 0.3
        }
    }
}
```

---

### 7.4 risk.conf

JSON **对象**，由 [`risk_config_t::parse`](../src/core/trade/risk/risk_config_t.cpp) 解析后交给 Ts 账本（`order_ledger_t::reload_config`）和账户关卡。字段全集见 [CONFIG.md § risk.conf](CONFIG.md#riskconf)。

| 字段 | 必填 | 说明 |
|------|------|------|
| `total_margin` | 是 | 账户总可用保证金（初始 `remain_margin`） |
| `default_max_size` | 否 | 单合约默认最大持仓；缺省读为 **0** |
| `default_max_net_size` | 否 | 单合约默认最大净持仓；缺省读为 **0** |
| `max_size` | 否 | map：`port → 最大持仓手数`；经 `symbol_parser` 转 contract |
| `max_net_size` | 否 | map：`port → 最大净持仓`；同上 |
| `margin` | 否 | map：`port → 保证金率`（占名义价值比例） |
| `close_order` | 否 | map：`port → 平仓顺序类型` |
| `long_yesterday` | 否 | map：`contract → 昨多头持仓`（启动时灌入） |
| `long_today` | 否 | map：`contract → 今多头持仓` |
| `short_yesterday` | 否 | map：`contract → 昨空头持仓` |
| `short_today` | 否 | map：`contract → 今空头持仓` |

> **注意**：示例 [`risk.conf`](../config/risk.conf) 未配置 `default_max_*` 与 `max_net_size`，运行时二者为 **0**；若某合约未出现在 `max_size` map 中，也会回落到 `default_max_size=0`，导致 **拒单**（`EXCEED_MAX_POS`）。路径 B 小样 PnL=0 常见原因之一。

**示例**：

```json
{
    "total_margin": 100000,
    "max_size": {
        "rb": 10
    },
    "margin": {
        "rb": 0.1
    }
}
```

---

### 7.5 对齐检查清单

上线或换数据前，逐项核对：

| # | 检查项 |
|---|--------|
| 1 | tick 录播 `contract` == `symbol_list.conf` 中各 port 的 `contract` |
| 2 | `strategy_info.signals` 的 **每个键** 存在于 `signals.conf` |
| 3 | `signals.conf` 中每个因子的 `port`（及 `dep`）存在于 `symbol_list.conf` |
| 4 | `strategy_info.trade_symbol` 存在于 `symbol_list.conf` |
| 5 | tick 时间戳落在 `strategy_info.trading_hours` 定义时段内 |
| 6 | `risk.conf` 对 `trade_symbol` 对应 port 配置了合理的 `max_size` / `max_net_size`（避免默认 0 拒单） |

---

## 8. 自备真实数据

### 7.1 tick 录播格式

- 文件：**4 字节小端长度 + `market_data_t` protobuf**（与 `MdReplayer` 一致）。
- 生成小样：`bash scripts/run-ploutus.sh python2 src/examples/python/backtest/generate_replay_sample.py [条数] [输出路径]`
- 校验：`verify_replay_sample.py`
- **时间戳**：策略 `trading_hours` 使用 C++ `nano_in_day`；`generate_replay_sample.py` 默认从 **09:00** 日内时间起算（见该脚本 `_session_base_ns()`）。自备数据须落在策略配置的交易时段内（如 `09:00–15:00`）。

### 7.2 market_update 格式

- 由 **`SignalDumper`** 或线上录播管线产生；每条为 **长度前缀 + `market_update_t`**（含 `market_data` + `signals[]`）。
- 不要用纯 tick 文件直接喂给 `RegressionFast`。

### 7.3 环境变量

| 变量 | 含义 |
|------|------|
| `PLOUTUS_HOME` / `PLOUTUS_BUILD` | 运行时目录（默认 `build/ploutus`） |
| `PLOUTUS_REPLAY_DIR` | tick 目录 |
| `PLOUTUS_REPLAY_FILE` | tick 文件名或路径 |
| `PLOUTUS_MARKET_UPDATE_FILE` | `market_update` 输出/输入路径 |
| `PLOUTUS_TRADING_DAY` | 交易日（默认 `20161111`） |
| `PLOUTUS_STRATEGY` | 策略名（默认 `regression.smoke`） |
| `PLOUTUS_CONFIG_DIR` | conf 目录（默认仓库根 `config/`） |
| `PLOUTUS_REPLAY_TICKS` | 自动生成小样 tick 条数（默认 `200`） |
| `PLOUTUS_REPLAY_BASE_PX` | 小样基准价（默认 `3200`，rb） |
| `PLOUTUS_TD_PASS_RATE` | `TdRander` 放行率（路径 A，默认 `1.0`；C++ demo 放行的单按盘口撮合） |
| `PLOUTUS_SLIPPAGE` | `TdMarket` 滑点（路径 B，默认 `0.0`） |

示例：

```bash
export PLOUTUS_REPLAY_FILE=/data/20161111_rb.new
export PLOUTUS_MARKET_UPDATE_FILE=/data/20161111.market_update
export PLOUTUS_TRADING_DAY=20161111
export PLOUTUS_STRATEGY=rb.1

bash scripts/run-ploutus.sh python2 src/examples/python/backtest/dump_market_update.py
bash scripts/run-ploutus.sh python2 src/examples/python/backtest/run_factor_backtest.py
```

---

## 9. 示例脚本索引

| 脚本 | 路径 | 用途 |
|------|------|------|
| `run_factor_replay.py` | `src/examples/python/` | **路径 A**：单次带因子回放 + Strategy |
| `dump_market_update.py` | `src/examples/python/` | **路径 B 阶段 1**：落盘 `market_update` |
| `run_factor_backtest.py` | `src/examples/python/` | **路径 B 阶段 2**：`RegressionFast` |
| `generate_replay_sample.py` | `src/examples/python/` | 生成/转换 tick 小样 |
| `replay.py` | `src/examples/python/` | 仅 tick 落盘（非策略回测） |
| `trade_server.py` | `src/examples/python/` | Ts+Ss+Strategy：`start()` + 回放（非路径 A 统计） |

---

## 10. Python API 摘要

### 9.1 路径 A（Ts + Ss + Strategy）

```python
import ploutus_env
ploutus_env.setup()
from ploutus import conf, mkt, prc, log

conf.add("signal", ploutus_env.config_path("signals.conf"))
conf.add("symbol", ploutus_env.config_path("symbol_list.conf"))
conf.add("strategy", ploutus_env.config_path("strategy_info.conf"))
conf.add("risk", ploutus_env.config_path("risk.conf"))

engine = mkt.Engine()      # 结束时按 策略 -> Md -> Ss -> Ts -> Td 关停
td = engine.add_td(mkt.TdRander(pass_rate=1.0))
md = engine.add_md(mkt.MdReplayer([tick_file]))
ss = engine.add_ss(mkt.Ss(md, multithread=False))
ts = engine.add_ts(mkt.Ts(td))
strat = engine.add_strategy(prc.Strategy("regression.smoke", "20161111", ts, ss))

strat.start()
md.run(0)
ts.wait_idle()             # Ts 在自己的线程上处理订单：等它处理完，PnL 才完整
engine.shutdown()
strat.show_pnl()
```

### 9.2 路径 B（SignalDumper + RegressionFast）

```python
from ploutus import conf, mkt, prc, backtest
from ploutus.simulator import TdMarket

# 阶段 1
ss = mkt.Ss(md, multithread=False)
dumper = prc.SignalDumper(ss, update_file, "09:00:00", "15:00:00")
md.run(0)
dumper.print_stat()

# 阶段 2
md = mkt.MdReplayer([tick_file])
td = TdMarket(md, slippage=0.0)
rf = backtest.RegressionFast(update_file, tradingday, td)
rf.run("regression.smoke")
pnl, filled, rejected, filled_qty, cancel_qty, last_ts, slip = rf.get_stat()
```

---

## 11. C++ 阅读顺序（深入）

1. [`src/core/backtest/exchange/md_replayer_t.h`](../src/core/backtest/exchange/md_replayer_t.h) — tick 回放  
2. [`src/core/signal/signal_server_t.h`](../src/core/signal/signal_server_t.h) — 因子服务  
3. [`src/core/pricer/strategy/regression_t.h`](../src/core/pricer/strategy/regression_t.h) — 策略核心  
4. [`src/core/pricer/strategy/signal_dumper_t.h`](../src/core/pricer/strategy/signal_dumper_t.h) — `market_update` 落盘  
5. [`src/core/backtest/bridge/regression_fast_t.h`](../src/core/backtest/bridge/regression_fast_t.h) — bridge 回测  
6. [`src/python/scripts/backtest.py`](../src/python/scripts/backtest.py) — Python ctypes 封装  

注意命名空间：`ploutus::bridge::regression_host_t`（回测包装）与 `ploutus::pricer::strategy::regression_t`（策略实现）**不是同一个类**（回测包装以前也叫 `regression_t`，已改名）。

---

## 12. 常见问题

| 现象 | 原因 | 处理 |
|------|------|------|
| `replay.py` 能跑但没有 PnL | 未走 Strategy/bridge | 使用路径 A 或 B |
| `market_update bytes: 0` | 合约与 `symbol_list` 不一致；或 Ss 多线程竞态 | 使用 `rb1705` tick；`Ss(..., multithread=False)` |
| `TRADING_HOURS ... NOT in trading hours` | tick 时间戳不在策略时段 | 用 `generate_replay_sample.py` 生成，或修正自备数据时间 |
| `RegressionFast` 报错/无数据 | 输入为纯 tick 而非 `market_update` | 先跑 `dump_market_update.py` |
| bridge 里用 `TdRander` | API 不匹配 | 改用 `TdMarket` / `TdPats` |
| 因子算了但从不下单 | 阈值过高或样本太短 | 调 `strategy_info.conf`；加长录播 |
| PnL=0 但有报单日志 | 仿真风控拒单（如 `max_net_size`） | 检查 `risk.conf` 与 Trade Server 初始化 |

---

## 13. 与 CI / 单测

- 本地构建回测：[`scripts/build-replay.sh`](../scripts/build-replay.sh)  
- 单测说明（用例清单、`build-ut`）：[tests/README.md](../tests/README.md)  
- bridge（**14** 例，4 个源文件）：[`tests/backtest/`](../tests/backtest/) — `cd build-ut/ploutus && ./ut "[bridge]"`  
- 策略 regression（**17** 例）：[`regression_smoke_test.cpp`](../tests/strategy/regression_smoke_test.cpp) — `./ut "[regression]"`（含 golden、订阅 ACK 与 bridge 共 **28** 例）  

---

## 相关文档

| 主题 | 文档 |
|------|------|
| **文档总索引** | [docs/README.md](README.md) |
| **bridge C++ 内部** | [src/core/backtest/bridge/README.md](../src/core/backtest/bridge/README.md) |
| **四类 JSON 配置** | [CONFIG.md](CONFIG.md) |
| **全链路（路径 A）** | [E2E_PIPELINE.md](E2E_PIPELINE.md) |
| **学习路径 Phase 7** | [LEARNING.md](LEARNING.md#phase-7bridge-回测与-python-扩展) |
| **录播冒烟** | [CI_REPLAY.md](CI_REPLAY.md) |
| **示例脚本** | [src/examples/README.md](../src/examples/README.md)、[src/examples/cpp/README.md](../src/examples/cpp/README.md) |
| **构建预设** | [CONTRIBUTING.md](CONTRIBUTING.md)、[scripts/README.md](../scripts/README.md) |
| **排错** | [TROUBLESHOOTING.md](TROUBLESHOOTING.md) |
