# `pricer_type` 策略类型参考

> **权威范围**：`strategy_info.conf` 字段 **`pricer_type`** 的全部 13 种取值——消息路由、触发时机、决策逻辑、关键配置与代码文件。  
> **关联文档**：因子合成与 `exec_mode` 定价见 [SIGNAL_TO_ORDER.md](SIGNAL_TO_ORDER.md)；配置字段见 [CONFIG.md](CONFIG.md)；C++ 文件索引见 [pricer/strategy/README.md](../src/core/pricer/strategy/README.md)。

---

## 导读

`pricer_type` 决定 `regression_t` 用哪个交易模式类（`pricer_mode_t` 子类，见 [`modes/pricer_modes.h`](../src/core/pricer/strategy/modes/pricer_modes.h)）。`regression_t::recv` 处理完公共状态后，把 **`PUB_MKT`** / **`PUB_SIG`** / **`ORD_STS`** 交给该模式的 `on_market` / `on_signal` / `on_result`。[`regression_t_initialization.cpp`](../src/core/pricer/strategy/regression_t_initialization.cpp) 把字符串映射为枚举，由 [`pricer_mode_t::create`](../src/core/pricer/strategy/pricer_mode_t.cpp) 建模式（未知取值直接抛异常，`new_strategy` 失败）；模式的 `init` 读本模式参数并设置：

| 标志 | 含义 |
|------|------|
| `use_signal` | 是否订阅 Signal Server 因子（`SUB_SIG`） |
| `use_bigsig` | 是否维护大信号 `bigsig` 状态 |
| `use_losswin` | 是否启用 `losswin_handler_t` bracket 链 |

---

## 1. 枚举总表

定义见 [`regression_stat_t.h`](../src/core/pricer/strategy/regression_stat_t.h)：

| 值 | 枚举名 | 中文含义 | 模式类文件 | 因子 | bigsig | losswin |
|----|--------|----------|----------|:----:|:------:|:-------:|
| 0 | `SAME_TICK_PATS` | 同 tick 双边 GFD 挂单（PATS） | `modes/pats_mode_t.cpp` | ✓ | ✓ | ✗ |
| 1 | `SAME_TICK_TAKER` | 同 tick 吃单 take | `modes/take_mode_t.cpp` | ✓ | ✓ | ✗ |
| 2 | `NEXT_TICK_MR` | 下一 tick 均值回归 take | `modes/take_mode_t.cpp` | ✓ | ✓ | ✗ |
| 3 | `NEXT_TICK_MR_BIG_SIG` | 下一 tick MR + 大信号过滤 | `modes/take_mode_t.cpp` | ✓ | ✓ | ✗ |
| 4 | `NEXT_TICK_SWING` | 大信号波段 + trailing 止损 | `modes/swing_mode_t.cpp` | ✓ | ✓ | ✗ |
| 5 | `EARLY_NEXT_TICK_MR` | 延迟线程提前 IOC | `modes/fast_mode_t.cpp` | ✓ | ✓ | ✗ |
| 6 | `NEXT_TICK_TOP` | 采样窗 top 信号 + bracket | `modes/top_mode_t.cpp` | ✓ | ✗ | ✓ |
| 7 | `BAR_TOP` | 时间 bar 收束 top + HL 位置 | `modes/bartop_mode_t.cpp` | ✓ | ✗ | ✗ |
| 8 | `DAILY_PLAIN` | 日频 score 调仓 | `modes/daily_mode_t.cpp` | ✗ | ✗ | ✗ |
| 9 | `BAR_INTERVAL` | 定时 checkpoint + top 信号 | `modes/bar_interval_mode_t.cpp` | ✓ | ✗ | ✓ |
| 10 | `VOLUME_REVERSE` | checkpoint 放量反转 | `modes/volume_reverse_mode_t.cpp` | ✓ | ✗ | ✓ |
| 11 | `VOLUME_BAR` | 成交量 bar checkpoint | `modes/volume_bar_mode_t.cpp` | ✓ | ✗ | ✓ |
| 12 | `INTRADAY_VOLUME` | 日内量价/OI 突破 | `modes/intraday_volume_mode_t.cpp` | ✗ | ✗ | ✓ |

> **`NEXT_TICK_TOP`**：配置字符串以 `NEXT_TICK_TOP` 为前缀即可匹配（如 `NEXT_TICK_TOP_STD`）。

---

## 2. `recv` 路由

代码入口：[`regression_t.cpp`](../src/core/pricer/strategy/regression_t.cpp) 的 `regression_t::recv`。

```mermaid
flowchart TB
    subgraph sig["PUB_SIG"]
        US["update_signal → last_signal"]
        BS["use_bigsig → update_bigsig"]
        ST["mode_->after_update → mode_->on_signal"]
        US --> BS --> ST
    end
    subgraph mkt["PUB_MKT"]
        LW{"use_losswin?"}
        LWY["losswin_handler_->recv 先处理"]
        R["time / mkt 状态 → mode_->after_update → mode_->on_market"]
        LW -->|是| LWY --> R
        LW -->|否| R
    end
    subgraph ord["ORD_STS done"]
        RES["mode_->on_result（默认 update_trading_status）"]
    end
```

### 2.1 路由对照表

`on_result` 未列出的模式都用基类默认实现（只调 `update_trading_status`）。

| `pricer_type` | 模式类 | `on_signal`（PUB_SIG） | `on_market`（PUB_MKT） | `on_result`（ORD_STS） |
|---------------|--------|-----------|-----------|-----------|
| `NEXT_TICK_MR` / `NEXT_TICK_MR_BIG_SIG` | `take_mode_t` | — | `take_md_logic` | 默认 |
| `SAME_TICK_TAKER` | `same_tick_mode_t` | `same_tick_signal_logic` | `same_tick_md_logic` | 默认 |
| `SAME_TICK_PATS` | `pats_mode_t` | — | `pats_md_logic` | 打印持仓 + 默认 |
| `EARLY_NEXT_TICK_MR` | `fast_mode_t` | —（`after_update` 刷新 FAST 快照） | `fast_md_logic` | 默认 |
| `NEXT_TICK_SWING` | `swing_mode_t` | — | `swing_md_logic` | 默认 |
| `NEXT_TICK_TOP` | `top_mode_t` | — | `top_md_logic` | 默认 |
| `BAR_TOP` | `bartop_mode_t` | — | `bartop_md_logic` | 默认 |
| `BAR_INTERVAL` | `bar_interval_mode_t` | — | `bar_interval_md_logic` | 默认 |
| `VOLUME_REVERSE` | `volume_reverse_mode_t` | — | `volume_reverse_md_logic` | 默认 |
| `VOLUME_BAR` | `volume_bar_mode_t` | — | `volume_bar_md_logic` | 默认 |
| `DAILY_PLAIN` | `daily_mode_t` | 不订阅因子 | `daily_plain_md_logic` | 记入场 / 出场价 |
| `INTRADAY_VOLUME` | `intraday_volume_mode_t` | 不依赖因子 | `intraday_volume_md_logic` | 默认 |

`stop()` 时是否撤单并平掉全部持仓由 `close_on_stop()` 决定：`NEXT_TICK_TOP`、`BAR_INTERVAL` 返回 false（bracket 由 losswin 自行收尾），其余为 true。

`use_losswin==true` 时，每个 `PUB_MKT` 会先进入 `losswin_handler_->recv` 处理 bracket 挂单回报，再进入对应 `*_md_logic`。

---

## 3. Tick 级 take / 均值回归系

共用 [`modes/take_mode_t.cpp`](../src/core/pricer/strategy/modes/take_mode_t.cpp) 的 `prepare_take_order` / `take_trading_logic`（**除 `EARLY_NEXT_TICK_MR`**）。核心阈值公式与 [SIGNAL_TO_ORDER.md §1.3](SIGNAL_TO_ORDER.md#13-take_md_logic--prepare_take_ordernext_tick_mr) 相同。

初始化：`init_take_param`（[`modes/take_mode_t.cpp`](../src/core/pricer/strategy/modes/take_mode_t.cpp)）读取 `take`、`low_take`、可选 `late_exec`。

### 3.1 `NEXT_TICK_MR`（值 2，默认 smoke）

| 维度 | 说明 |
|------|------|
| **中文** | 下一 tick 均值回归吃单 |
| **触发** | **PUB_MKT**；`update_cmpl_signal` 要求行情 exchange 时间 **>** 信号时间 |
| **决策** | `tgt_px = signal_value×tick + signal.mid_px`；与 spread 换算的四条 `take`/`low_take` 阈值线比较 → 开/平/空/回补 |
| **下单** | `take_trading_logic` → 按 **`exec_mode`** 定价（见 [SIGNAL_TO_ORDER.md §2](SIGNAL_TO_ORDER.md#2-下单价格怎么定)） |
| **配置** | `take`, `low_take`, `signals`, `model_type`, `exec_mode`, `size`；`big_sig_*` 可选（本模式不用于过滤） |
| **代码** | `take_mode_t`：`take_md_logic`, `prepare_take_order`, `take_trading_logic` |

### 3.2 `SAME_TICK_TAKER`（值 1）

| 维度 | 说明 |
|------|------|
| **中文** | 同 tick 立即 take |
| **触发** | **PUB_MKT** 或 **PUB_SIG**；`update_cmpl_signal_same_tick`（exchange 时间 **==** 信号时间） |
| **决策** | 阈值规则同 MR，但 `tgt_px = signal_value×tick + **当前 mid_px**`（非 `signal.mid_px`） |
| **相对 MR** | 不等下一 tick，延迟更低；信号先于行情到达时在 **PUB_SIG** 直接 `take_trading_logic` |
| **下单** | 同 MR，`exec_mode` 生效 |
| **配置** | 同 MR |
| **代码** | `same_tick_md_logic`, `same_tick_signal_logic`, 共用 `prepare_take_order` / `take_trading_logic` |

### 3.3 `NEXT_TICK_MR_BIG_SIG`（值 3）

| 维度 | 说明 |
|------|------|
| **中文** | 下一 tick MR + 大信号过滤 |
| **触发** | 同 `NEXT_TICK_MR` |
| **决策** | 在 MR 四阈值基础上：<br>• 开多：`tgt_px > buy_take_px` **且** `bigsig ≥ 0`<br>• 开空：`tgt_px < sell_take_px` **且** `bigsig ≤ 0`<br>• 平多：`tgt_px < sell_low_take_px` **或** `bigsig > 0`<br>• 平空：`tgt_px > buy_low_take_px` **或** `bigsig < 0` |
| **相对 MR** | 开仓更严（需 bigsig 同向）；平仓更宽（OR bigsig） |
| **配置** | MR 字段 + **`big_sig_pos` / `big_sig_neg` / `big_sig_type`**（`fixed` 或 `max_open`） |
| **代码** | `prepare_take_order` 内 `pricer_type == NEXT_TICK_MR_BIG_SIG` 分支 |

### 3.4 `EARLY_NEXT_TICK_MR`（值 5）

| 维度 | 说明 |
|------|------|
| **中文** | 略提前于下一 tick 的异步 IOC |
| **触发** | **PUB_MKT** → `fast_md_logic` 在本模式的执行线程（`runtime::actor_t`）上登记 `late_exec` 后到期的定时任务；策略 `shutdown()` 时排着的任务作废、线程 join |
| **决策** | 到期后读 **`last_signal`**（非 `cmpl_signal`）；`tgt_px = 当前 mid + signal_value×tick`；按 take/low_take 算四条 **IOC 限价**（`floor`/`ceil` 对齐 tick）；`bigsig` 过滤开仓；反向 `bigsig` 平仓走 `smart_market_order` |
| **相对 MR** | **不用 spread 阈值线**；忽略 `exec_mode`（硬编码 IOC / market）；`theo_position ≠ 0` 时跳过 |
| **配置** | `take`, `low_take`, **`late_exec`**（纳秒，默认 **450**）, `big_sig_*` |
| **代码** | [`modes/fast_mode_t.cpp`](../src/core/pricer/strategy/modes/fast_mode_t.cpp) |

### 3.5 Tick take 系对比

| 维度 | `NEXT_TICK_MR` | `SAME_TICK_TAKER` | `NEXT_TICK_MR_BIG_SIG` | `EARLY_NEXT_TICK_MR` |
|------|----------------|-------------------|------------------------|----------------------|
| 信号对齐 | 下一 tick（`>`） | 同 tick（`==`） | 下一 tick | 读 `last_signal`，不经过 cmpl |
| `tgt_px` 基准 | `signal.mid_px` | 当前 mid | `signal.mid_px` | 当前 mid |
| bigsig | 可选，不参与过滤 | 可选 | **过滤开/平** | **过滤开/平** |
| 定价 | `exec_mode` | `exec_mode` | `exec_mode` | IOC 限价 / market |
| spread 阈值 | ✓ | ✓ | ✓ | ✗ |

---

## 4. Tick 级特殊（PATS / Swing / TOP）

### 4.1 `SAME_TICK_PATS`（值 0）

| 维度 | 说明 |
|------|------|
| **中文** | 双边 GFD 做市报价带 |
| **触发** | **PUB_MKT**；`update_cmpl_signal`（下一 tick 对齐，同 MR） |
| **决策** | `tgt_px = signal.mid_px + signal_value×tick`；<br>`bid_signal`：`curr_ask - take > tgt_px`；`ask_signal`：`curr_bid + take < tgt_px`；<br>在 **bid/ask 各挂 GFD 1 手**；维护 `tgt_px ± low_take` 报价带，偏离 best±**5 tick** 撤单 |
| **下单** | `gfd_limit_order`（maker，非 take 穿透）；**不读 `exec_mode`** |
| **配置** | `take`, `low_take`（必填）, `signals`。`pats_mode_t` 继承 `take_mode_t`，初始化走 `init_take_param` |
| **代码** | [`modes/pats_mode_t.cpp`](../src/core/pricer/strategy/modes/pats_mode_t.cpp) |

**vs take 系**：不穿透 spread，双边被动挂单；同一 tick 可维护多笔 GFD。

### 4.2 `NEXT_TICK_SWING`（值 4）

| 维度 | 说明 |
|------|------|
| **中文** | 大信号波段 + trailing 止损 |
| **触发** | **PUB_MKT**；`update_cmpl_signal` + `update_bigsig` |
| **入场** | `bigsig` 有效且 `last_order_time < bigsig_time`；<br>多：`ask ≤ bigsig_px - take×tick`；空：`bid ≥ bigsig_px + take×tick` → `smart_market_order` |
| **出场** | 持仓中 trailing 回撤 **`stop_loss` tick** 或 `theo_u_pnl` 达 **`take_profit`** → 市价平仓 |
| **下单** | 全程 `smart_market_order`（IOC）；**不读 `exec_mode`** |
| **配置** | **`take`**（相对 bigsig 价的入场偏移）, **`stop_loss`**, **`take_profit`**, `big_sig_*` |
| **代码** | [`modes/swing_mode_t.cpp`](../src/core/pricer/strategy/modes/swing_mode_t.cpp)；`init_swing_param` |

**vs MR**：不看 `tgt_px` 阈值线；持波段仓；同一 bigsig 不重复入场。

### 4.3 `NEXT_TICK_TOP`（值 6）

| 维度 | 说明 |
|------|------|
| **中文** | 固定采样窗后 top 方向 + losswin bracket |
| **触发** | **PUB_MKT**；`sample_stime`～`sample_etime` 累积 `sample_signals_` |
| **决策** | `sample_etime` 后按 `trade_logic` 调用 `top_open_logic` / `top_std_logic` / `top_sum_logic` → `losswin_handler::place_adjust_orders`；可选 `check_points_flatten` 量反转保护 → STOPPED；`flat_time` / 收盘强平 |
| **下单** | losswin bracket（`adjust[]` 多档 limit/market）；**不读 `exec_mode`** |
| **配置** | `take`, `top_size`, `sample_stime`, `sample_etime`, `flat_time`, `adjust`, `stop_loss`, `take_profit`, `trade_logic`, `px_move`, `pos_thresh`/`neg_thresh`, `check_points_flatten`, `volume_reverse_ratio` |
| **代码** | [`modes/top_mode_t.cpp`](../src/core/pricer/strategy/modes/top_mode_t.cpp) |

**vs BAR_INTERVAL**：按**固定 wall-clock 采样窗**一次性开仓，而非滚动 checkpoint；开仓后取消因子订阅（`unsubscribe_signal`）。

---

## 5. Bar 级

Bar 聚合辅助：[`utils.h`](../src/core/pricer/strategy/utils.h) 的 `update_bar_data`。

### 5.1 `BAR_TOP`（值 7）

| 维度 | 说明 |
|------|------|
| **中文** | 时间 bar 收束 top 信号 + 高低价位置 |
| **触发** | **PUB_MKT**；**`bar_size`** 时间 bar（相对 `trading_hours.stime`） |
| **决策** | bar 内采样信号；**新 bar** 时对样本排序取 top `pos/neg` 均值，与 `take`、**`hl_ratio`**（相对**前 bar** 高低价的位置 0~1）定方向 → `smart_market_order` 调仓；bar 内 `theo_u_pnl` 触 `take_profit`/`stop_loss` 平仓 |
| **样本量** | 需 `sample_signals_.size() > 50 × top_size`，否则跳过 |
| **下单** | 策略直调 `smart_market_order`；**无 losswin 链** |
| **配置** | **`bar_size`**, `take`, `top_size`, `hl_ratio`, `stop_loss`, `take_profit`, `signals` |
| **代码** | [`modes/bartop_mode_t.cpp`](../src/core/pricer/strategy/modes/bartop_mode_t.cpp) |

**vs BAR_INTERVAL**：按**固定时长 bar** 而非 wall-clock checkpoint；无 `market_px` 锚点；策略内止盈止损而非 losswin bracket。

### 5.2 `BAR_INTERVAL`（值 9）

| 维度 | 说明 |
|------|------|
| **中文** | 定时 checkpoint + top 信号 |
| **触发** | **PUB_MKT**；tick 间累积信号；**`checkpoints[]`**（最多 10 个，到期后左移）到期 |
| **决策** | checkpoint：`get_top_sample` / 标准化 top → `signal_value`；结合 **current_px vs market_px**（±1 tick）决定 OPEN / REVERSE / FLAT；`adjust[]` 挂 limit/market bracket |
| **下单** | `losswin_handler::place_adjust_orders` + checkpoint 平仓 `stop_order` |
| **配置** | `checkpoints`, `take`, `top_size`, `standardized`, `adjust`, `stop_loss`, `take_profit`, `flat_time` |
| **代码** | [`modes/bar_interval_mode_t.cpp`](../src/core/pricer/strategy/modes/bar_interval_mode_t.cpp) |

**vs BAR_TOP**：checkpoint 由配置时刻驱动；用 **`market_px`**（首 tick 中间价）作价格锚；losswin 管理 bracket。

---

## 6. 成交量 / checkpoint 级

三者均 **`use_losswin=true`**，不依赖 tick 级 `prepare_take_order`。

### 6.1 `VOLUME_REVERSE`（值 10）

| 维度 | 说明 |
|------|------|
| **中文** | checkpoint 区间放量 + 多因子合成反转 |
| **触发** | **PUB_MKT**；**`checkpoints[]`** |
| **校准** | `base_volume_time` 后计算 `base_volume = end_volume - start_volume` |
| **决策** | 区间 **`period_volume > volume_thresh × base_volume`** 且 composite signal（`trade_logic` 位掩码：`Mean` / `Px` / `Std` 之和）同向 → OPEN/REVERSE + losswin bracket |
| **配置** | `checkpoints`, `base_volume_time`, `volume_thresh`, `mean_take`, `px_take`, `std_take`, `trade_logic`, `adjust`, `stop_loss`, `take_profit`, `flat_time`, `one_reverse` |
| **代码** | [`modes/volume_reverse_mode_t.cpp`](../src/core/pricer/strategy/modes/volume_reverse_mode_t.cpp) |

**vs VOLUME_BAR**：触发条件是 **checkpoint 区间内成交量**，而非累计量 bar；需 **`volume_thresh × base_volume`** 双重条件。

### 6.2 `VOLUME_BAR`（值 11）

| 维度 | 说明 |
|------|------|
| **中文** | 成交量 bar 收束 checkpoint |
| **触发** | **PUB_MKT**；累计成交量达 **`night_volume × volume_thresh`**（相对 `current_volume`） |
| **决策** | 量 bar 完成 → `mean` + `px` + `TopStd` 组合 signal（`trade_logic` 位掩码）→ 开/反向 + `place_adjust_orders`；`max_trades` 每触发递减 |
| **配置** | `volume_thresh`, `night_volume`, `mean_take`, `px_take`, `topstd_take`, `trade_logic`, `max_trades`, `adjust`, `stop_loss`, `take_profit`, `flat_time` |
| **代码** | [`modes/volume_bar_mode_t.cpp`](../src/core/pricer/strategy/modes/volume_bar_mode_t.cpp) |

**vs VOLUME_REVERSE**：按**绝对成交量增量**切 bar，不要求超过 base_volume 倍数；signal 合成方式类似但字段名不同（`topstd_take` vs `std_take`）。

### 6.3 `INTRADAY_VOLUME`（值 12）

| 维度 | 说明 |
|------|------|
| **中文** | 日内量价 + 持仓量（OI）突破 |
| **触发** | **PUB_MKT**；**5 段 `check_points`** + `volume_thresholds` map（stage 0~5 状态机） |
| **校准** | `open_volume_time` 记 open_volume；`base_volume_time` 前持续更新 `base_volume` |
| **决策** | 第 1 个 checkpoint 只定起点；之后每个 checkpoint 看上一段：**区间成交量 > thresh×base_volume** 且 **OI 增加**（`oi_close > oi_open`）且 **价格有变动**（`px_close ≠ px_open`）→ 顺价格方向按 `stops_sizes` 多档 `place_limit_order` bracket，**当天不再开仓** |
| **下单** | 开仓 GFD 被动挂单：多挂买一、空挂卖一；每档止损 = `stops_sizes` 的键（tick）；止盈固定 10000 tick（截到涨跌停），等于不止盈 |
| **收盘** | `flat_time`（交易时段内）或 CLOSE_TIME → `losswin_handler::terminate(terminate)`：撤未成交单，分 `terminate` 个 tick 平仓，之后 STOPPED |
| **因子** | **不订阅** Signal Server（`use_signal=false`，`signal_ready=0`） |
| **配置** | `checkpoints`, `volume_thresholds`, `stops_sizes`, `open_volume_time`, `base_volume_time`, `flat_time`, `terminate` |
| **代码** | [`modes/intraday_volume_mode_t.cpp`](../src/core/pricer/strategy/modes/intraday_volume_mode_t.cpp) |

**vs VOLUME_***：纯行情量价/OI，**无因子**；多档 bracket 由 `stops_sizes` 定义（每档手数 + 止损 tick，无止盈）。配置注意事项见 [CONFIG.md §4.10](CONFIG.md#410-intraday_volume)。

### 6.4 成交量系对比

| 维度 | `VOLUME_REVERSE` | `VOLUME_BAR` | `INTRADAY_VOLUME` |
|------|------------------|--------------|-------------------|
| 触发 | checkpoint 时刻 + 区间放量 | 量 bar 阈值 | checkpoint + 量 + OI + 价 |
| 因子 | ✓ | ✓ | ✗ |
| signal 合成 | Mean/Px/Std 位掩码 | Mean/Px/TopStd | 价格方向 |
| 交易次数 | `one_reverse` 可选 | `max_trades` 递减 | 每天最多开仓一次 |

---

## 7. 日频

### 7.1 `DAILY_PLAIN`（值 8）

| 维度 | 说明 |
|------|------|
| **中文** | 日末 score 调仓 |
| **触发** | **PUB_MKT**；**`exec_time`（固定 14:59:55）** 且日盘（`is_day_session`） |
| **决策** | 从行情字段算 `score`（`ma5_ratio`、`volume_ratio`、bar 合成等）；`score > take` 开/翻多、`score < -take` 开/翻空、`low_take` 带 flatten；手数由 `capital`/`fund_bias`/`multiplier` 动态 sizing；持仓中按 high/low 触发 **`stop_loss`** |
| **因子** | **不订阅**（`use_signal=false`）；`PUB_SIG` 不参与 |
| **下单** | `smart_market_order`；**不读 `exec_mode`** |
| **配置** | `ma5`, `volume_prev1/2`, `volume_ratio`, `ma_ratio`, `mr_ratio`, `take`, `low_take`, `capital`, `fund_bias`, `stop_loss`, `pos`, `px_enter` |
| **代码** | [`modes/daily_mode_t.cpp`](../src/core/pricer/strategy/modes/daily_mode_t.cpp) |

---

## 8. `exec_mode` 适用范围

| 类别 | 是否读 `exec_mode` | 说明 |
|------|:------------------:|------|
| take 系（MR / SAME_TICK / BIG_SIG） | ✓ | `take_trading_logic` 分支 |
| `EARLY_NEXT_TICK_MR` | ✗ | 硬编码 IOC / market |
| `SAME_TICK_PATS` | ✗ | 固定 GFD bid/ask |
| `NEXT_TICK_SWING` | ✗ | 固定 `smart_market_order` |
| `BAR_TOP` | ✗ | 固定 `smart_market_order` |
| losswin 系（TOP / BAR_INTERVAL / VOLUME_* / INTRADAY_VOLUME） | ✗ | `losswin_handler` + `adjust[]` |
| `DAILY_PLAIN` | ✗ | 固定 `smart_market_order` |

定价细节见 [SIGNAL_TO_ORDER.md §2](SIGNAL_TO_ORDER.md#2-下单价格怎么定)。

---

## 9. 选型速查

| 若你需要… | 可考虑 |
|-----------|--------|
| 因子算完等下一 tick 再抢单（默认 smoke） | `NEXT_TICK_MR` |
| 因子与行情同 tick 立刻吃单 | `SAME_TICK_TAKER` |
| 大信号过滤假突破 | `NEXT_TICK_MR_BIG_SIG` |
| 略提前于下一 tick、固定延迟 IOC | `EARLY_NEXT_TICK_MR` |
| 双边 GFD 做市报价带 | `SAME_TICK_PATS` |
| 持波段仓 + trailing / 止盈 | `NEXT_TICK_SWING` |
| 固定采样窗后一次性 top 方向 + bracket | `NEXT_TICK_TOP` |
| 按时间 bar + HL 位置 | `BAR_TOP` |
| 按 wall-clock checkpoint + 价相对锚点 | `BAR_INTERVAL` |
| 放量 + 多因子合成反转 | `VOLUME_REVERSE` |
| 纯成交量 bar + 因子合成 | `VOLUME_BAR` |
| 纯量价 OI、无 Signal Server 因子 | `INTRADAY_VOLUME` |
| 日末 score 调仓 | `DAILY_PLAIN` |

---

## 10. 相关文档

| 主题 | 文档 |
|------|------|
| **因子 → 下单（smoke + exec_mode）** | [SIGNAL_TO_ORDER.md](SIGNAL_TO_ORDER.md) |
| **strategy_info.conf 字段** | [CONFIG.md](CONFIG.md) |
| **C++ 实现索引** | [pricer/strategy/README.md](../src/core/pricer/strategy/README.md) |
| **全链路七阶段** | [E2E_PIPELINE.md](E2E_PIPELINE.md) |
| **文档总索引** | [docs/README.md](README.md) |

**建议阅读顺序**：[SIGNAL_TO_ORDER.md](SIGNAL_TO_ORDER.md)（理解 MR + 定价）→ **本文**（选型与路由）→ [CONFIG.md](CONFIG.md)（填 conf）。
