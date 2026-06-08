# 配置文件说明（CONFIG）

> **本文件是四类 JSON 配置（signals / symbol / strategy / risk）的权威说明。** 回测上下文与对齐清单见 [BACKTEST.md](BACKTEST.md) §7。

本文说明 ploutus **策略 / 信号 / 风控** 常用的四类 JSON 配置：`signals.conf`、`symbol_list.conf`、`strategy_info.conf`、`risk.conf`。

示例文件目录：[src/examples/python/](../src/examples/python/)。

---

## 加载方式

C++ 侧通过 `conf_parser_t` 注册；Python 用 `ploutus.conf`：

```python
import ploutus_env
ploutus_env.setup()
from ploutus import conf

conf.add("signal", ploutus_env.config_path("signals.conf"))
conf.add("symbol", ploutus_env.config_path("symbol_list.conf"))
conf.add("strategy", ploutus_env.config_path("strategy_info.conf"))  # 或 strategy.conf
conf.add("risk", ploutus_env.config_path("risk.conf"))
```

| `conf.add` 名 | 解析器 | 消费者 |
|---------------|--------|--------|
| `signal` | `signal_parser_t` | Signal Server（`signal_server_t`） |
| `symbol` | `symbol_parser_t` | Ss、regression、`position_manage_t` |
| `strategy` | `strategy_parser_t` | `regression_t::init()`、`prc.Strategy` |
| `risk` | `risk_parser_t` | `position_manage_t`（Trade Server 风控） |

`conf.merge(name, path)` 可叠加同名校验块；`conf.dump` 导出合并结果（见 `test_conf.py`）。

### `strategy.conf` 与 `strategy_info.conf`

二者格式相同（顶层键 = 策略名）。示例中：

- **`strategy_info.conf`** — 含完整 `regression.smoke`（`trading_hours`、`model_type` 等），用于 **因子回测**（`run_factor_*.py`）。
- **`strategy.conf`** — 与上类似，另含 **`rb.1` / `rb.test` 最小 stub**；`trade_server.py` 等骨架示例使用。

生产环境请以 **`strategy_info.conf` 完整字段** 为模板，勿直接复制 stub 策略。

### 其它配置

| 文件 | 用途 |
|------|------|
| `ploutus.json` / `template.json` | 策略变量 JSON 模板（与 C++ regression 变量对应） |
| `all_vars_list.conf` | `test_conf.py` 演示用变量列表 |
| `instrs.txt` | 合约列表（TickDumper / 中间件客户端，非 conf 解析器） |

---

## 跨文件依赖

四份 conf **必须交叉引用一致**，否则 Ss 无法算因子、策略无法订阅、或 Ts 拒单。

```mermaid
flowchart TB
    tick["tick / 实盘行情\nmarket_data.contract"]
    sl["symbol_list.conf\nport → contract"]
    sig["signals.conf\n因子名 → port + var/..."]
    strat["strategy_info.conf\ntrade_symbol + signals 系数"]
    risk["risk.conf\nmax_size / margin（按 port）"]

    tick -->|"contract 一致"| sl
    sig -->|"port"| sl
    strat -->|"trade_symbol"| sl
    strat -->|"signals 键名"| sig
    risk -->|"port → contract"| sl
```

要点：

- 录播 tick 的 `contract` 须与 `symbol_list.conf` 中对应 port 的 `contract` 一致。
- `signals.conf` 每个因子的 `port`（及 `dep`）须在 `symbol_list.conf` 中存在。
- `strategy_info.conf` 的 `signals` **键名**须与 `signals.conf` 顶层键一致；`trade_symbol` 为 **port 名**（非 contract）。
- `risk.conf` 中 `max_size` / `margin` 等 map 的键为 **port 名**。

---

## signals.conf

JSON **对象**：顶层 **键 = 因子名**（全局唯一）。解析器：[`signal_parser_t`](../src/core/utils/signal_parser_t.cpp)。算法细节：[signal/README.md](../src/core/signal/README.md)（架构）、[algorithm/README.md](../src/core/signal/algorithm/README.md)（12 种 `var`）。

| 字段 | 必填 | 说明 |
|------|------|------|
| `port` | 是 | 品种 port，须在 `symbol_list.conf` 中存在 |
| `var` | 是 | 因子类型（见下表） |
| `len` | 否 | 窗口长度；缺省用算法默认值 |
| `calc` | 否 | 如 `DIFF`、`TYPE` |
| `pwr` | 否 | 如 `LINEAR` |
| `mode` | 否 | 如 `SHIFT` |
| `field` | 否 | 行情字段（部分 var） |
| `dep` | 否 | 依赖的 port（跨品种） |
| `beta` | 否 | 回归系数 |
| `std` | 否 | 标准差参数（uint64） |

**合法 `var`**：`bv`、`rel`、`return`、`tv`、`vi`、`wd`、`dv`、`ov`、`do`、`ts`、`bd`、`bo`。

> `name`、`type` 等字段 **仅供阅读**，`signal_parser_t` **不读取**；因子名以 JSON 顶层键为准。

示例：

```json
{
    "rb_bv_DIFF_LINEAR_SHIFT_1s": {
        "pwr": "LINEAR", "len": 1, "mode": "SHIFT",
        "var": "bv", "calc": "DIFF", "port": "rb"
    },
    "rb_tv_TYPE_5s": {
        "len": 5, "var": "tv", "calc": "TYPE", "port": "rb"
    }
}
```

---

## symbol_list.conf

JSON **对象**：顶层 **键 = port 名**（如 `rb`）。解析器：`symbol_parser_t`。

| 字段 | 必填 | 说明 |
|------|------|------|
| `contract` | 是* | 交易合约，如 `rb1705` |
| `ticksize` | 是 | 最小变动价位 |
| `multiplier` | 是 | 合约乘数 |
| `commission` | 是 | 手续费率 |
| `mode` | 是 | 手续费模式，如 `percentage` |
| `symbol` | 否 | 品种代码（常与 port 相同） |
| `max_price` / `min_price` | 否 | 涨跌停；缺省 NaN |

**使用者**：Ss 订阅、`regression` 换算 tick/乘数、`position_manage` 持仓与保证金。

示例：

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

## strategy_info.conf

JSON **对象**：顶层 **键 = 策略名**（如 `regression.smoke`），传给 `prc.Strategy(name, ...)` 或 `RegressionFast.run(name)`。解析器：`strategy_parser_t` → [`regression_t::init()`](../src/core/pricer/strategy/regression_t_initialization.cpp)。

### 常用字段（`NEXT_TICK_MR` / `regression.smoke`）

| 字段 | 必填 | 说明 |
|------|------|------|
| `pricer_type` | 是 | 策略逻辑类型（见下表） |
| `trade_symbol` | 是 | `symbol_list.conf` 中的 **port 名** |
| `size` | 是 | 报单手数 |
| `exec_mode` | 是 | `GFD_LIMIT`、`LIMIT`、`AG_LIMIT`、`MARKET` |
| `signals` | 是* | `signal_name → 系数`；键须存在于 `signals.conf` |
| `take` / `low_take` | 是* | take 模型上下阈值 |
| `model_type` | 是* | 如 `delta`（`use_signal=true` 时） |
| `big_sig_pos` / `big_sig_neg` / `big_sig_type` | 是* | 大信号阈值 |
| `max_loss` / `unrealized_max_loss` | 是 | 亏损上限；实际 = 配置 × ticksize × multiplier × size |
| `freeze_seconds` | 是 | 触发亏损暂停秒数 |
| `soft_alert` / `hard_alert` | 是 | 告警距离（**tick 数**） |
| `stime` / `etime` | 是 | 日盘起止时间 |
| `trading_hours` | 是 | 字符串数组 `"HH:MM-HH:MM"` |
| `force_flat_seconds` / `force_flat_times` | 否 | 强平 |
| `signal_time` | 否 | 默认 `"exchange"` |
| `late_exec` | 否 | take 延迟（纳秒，默认 450） |
| `has_max_min` | 否 | 涨跌停逻辑 |
| `signal_sample_size` | 否 | `big_sig_type=max_open` 时样本数 |

### `pricer_type` 主要取值

| 值 | 说明 |
|----|------|
| `NEXT_TICK_MR` | 路径 A/B 默认；下一 tick MR + take + 大信号 |
| `NEXT_TICK_MR_BIG_SIG` | 大信号变体 |
| `EARLY_NEXT_TICK_MR` | 提前版 |
| `SAME_TICK_PATS` / `SAME_TICK_TAKER` | 同 tick 系列 |
| `NEXT_TICK_SWING` | 需 `stop_loss`、`take_profit` |
| `BAR_INTERVAL` / `VOLUME_BAR` / `VOLUME_REVERSE` / `BAR_TOP` | Bar 类 |
| `DAILY_PLAIN` / `INTRADAY_VOLUME` | 不用 signal |

完整示例见 [strategy_info.conf](../src/examples/python/strategy_info.conf)。`rb.1`、`rb.test` 为 **最小 stub**，缺 `trading_hours` 等，勿作生产模板。

---

## risk.conf

JSON **对象**；`position_manage_t::reload_config` 读取。解析器：`risk_parser_t`。

| 字段 | 必填 | 说明 |
|------|------|------|
| `total_margin` | 是 | 账户总保证金 |
| `default_max_size` | 否 | 单合约默认最大持仓；缺省 **0** |
| `default_max_net_size` | 否 | 默认最大净持仓；缺省 **0** |
| `max_size` | 否 | map：`port → 最大持仓` |
| `max_net_size` | 否 | map：`port → 最大净持仓` |
| `margin` | 否 | map：`port → 保证金率` |
| `close_order` | 否 | map：`port → 平仓顺序` |
| `long_yesterday` / `long_today` / `short_*` | 否 | map：`contract → 持仓`（启动灌入） |

> 示例 [`risk.conf`](../src/examples/python/risk.conf) 未设 `default_max_*` 时，未出现在 map 中的合约 **max_size=0 → 拒单**（`EXCEED_MAX_POS`）。回测 PnL=0 常见原因之一。

示例：

```json
{
    "total_margin": 100000,
    "default_max_size": 10,
    "default_max_net_size": 10,
    "max_size": { "rb": 10 },
    "margin": { "rb": 0.1 }
}
```

---

## 对齐检查清单

上线或换录播数据前：

| # | 检查项 |
|---|--------|
| 1 | tick `contract` == `symbol_list` 各 port 的 `contract` |
| 2 | `strategy_info.signals` 每个键 ∈ `signals.conf` |
| 3 | `signals.conf` 各因子 `port`（及 `dep`）∈ `symbol_list` |
| 4 | `strategy_info.trade_symbol` ∈ `symbol_list` |
| 5 | tick 时间戳 ∈ `trading_hours` |
| 6 | `risk.conf` 对 trade port 配置了合理 `max_size` / `max_net_size` |

---

## 使用场景速查

| 场景 | 需加载的四 conf | 代表脚本 |
|------|-----------------|----------|
| 回放 + Ts + Ss + Strategy | 全部 | `run_factor_replay.py`、`trade_server_test.py` |
| 录 market_update + 路径 B 回测 | 全部 | `dump_market_update.py`、`run_factor_backtest.py` |
| Ts 骨架（仿真 Td） | 全部 | `trade_server.py`（`strategy.conf`） |
| 仅 tick 落盘 | 通常不需要 | `replay.py` |
| 仅 Ss 因子 dump | signal + symbol | 可只加载前两份 |

---

## 相关文档

| 主题 | 文档 |
|------|------|
| **回测中的 conf 对齐** | [BACKTEST.md](BACKTEST.md) |
| **Signal Server** | [signal/README.md](../src/core/signal/README.md) |
| **12 种 `var` 算法** | [algorithm/README.md](../src/core/signal/algorithm/README.md) |
| **策略执行** | [pricer/strategy/README.md](../src/core/pricer/strategy/README.md) |
| **Trade Server 风控** | [TRADE_SERVER.md](TRADE_SERVER.md) |
| **学习路径 Phase 5** | [LEARNING.md](LEARNING.md) |
| **示例 conf 路径** | [src/examples/README.md](../src/examples/README.md) |
| **文档总索引** | [docs/README.md](README.md) |
