# 因子如何变成下单指令

> **权威范围**：ploutus **策略执行层**如何把 Signal Server 算出的因子组合成交易决策，以及**下单价格**、**手数**从何而来。以默认示例 `regression.smoke`（`NEXT_TICK_MR`）为主；全链路阶段划分见 [E2E_PIPELINE.md](E2E_PIPELINE.md)。  
> **前置阅读**：因子怎么算见 [signal/README.md](../src/core/signal/README.md)；`pricer_type` 列表见 [pricer/strategy/README.md](../src/core/pricer/strategy/README.md)。

---

## 导读：这条链路解决什么问题

如果你已经知道因子值从哪来，下一步通常是：

- **因子 → 指令**：加权合成 `signal_value` 后，策略何时买/卖/平仓？
- **价格**：发单价格是不是直接用预测价 `tgt_px`？
- **手数**：`size`、`risk.conf`、`position_monitor` 各管什么？

本页用**白话 + 数字例子**回答以上问题，不依赖复杂公式。

---

## 整体流水线

可以想成一条流水线：

**因子计算（Signal Server）→ 合成一个「预测信号」→ 和当前盘口比 → 决定是否买/卖/平仓 → 定价格和手数 → 发给交易服务器**

```mermaid
flowchart LR
    Ss["Signal Server\nPUB_SIG"]
    Sig["update_signal\n加权 → signal_value"]
    Mkt["PUB_MKT tick"]
    Take["take_md_logic\nprepare_take_order"]
    OH["order_handler_t\nexec_mode 定价"]
    Ts["trade_server_t\n风控链"]
    Td["td 柜台"]

    Ss --> Sig
    Mkt --> Take
    Sig -.->|"cmpl_signal 对齐"| Take
    Take --> OH
    OH -->|"PLC_ORD"| Ts
    Ts --> Td
    Td -->|"ORD_STS"| OH
```

下面以 `regression.smoke`（`NEXT_TICK_MR`）为主说明。示例配置见 [`strategy_info.conf`](../src/examples/python/strategy_info.conf)。

---

## 1. 信号 → 决策路径

### 1.1 因子怎么合成一个数：`update_signal`

每当收到 **`PUB_SIG`**（一批因子算完了），策略调用 `regression_t::update_signal`（[`regression_t.cpp`](../src/core/pricer/strategy/regression_t.cpp)）：

1. **加权求和**：每个因子的值 × 配置里的系数，再加在一起。

   例如 `regression.smoke` 里：
   - `rb_bv_DIFF_LINEAR_SHIFT_1s` 系数 0.5
   - `rb_tv_TYPE_5s` 系数 0.3  
   → 合成值 `val = 0.5×因子1 + 0.3×因子2`

2. **两种模型**（由 `model_type` 决定，`delta` 或别的）：
   - **`delta`（差分模型）**：`signal_value = val`，直接当「偏离多少个最小价位（tick）」来用。
   - **非 delta（指数变换）**：先把 `val` 做 `exp(val/1000)-1`，再乘以当时中间价、除以 tick，换算成 tick 单位。

3. 同时记录：
   - `mid_px`：算信号那一刻的**中间价**（买一 + 卖一）÷ 2
   - `lastupdate`：信号时间戳

### 1.2 两种消息触发什么

| 消息 | 含义 | 策略做什么 |
|------|------|-----------|
| **`PUB_SIG`** | 因子更新了 | 调用 `update_signal`，更新 `last_signal`；若开了 bigsig 还会更新大信号 |
| **`PUB_MKT`** | 行情 tick 到了 | 更新交易时段/涨跌停状态；**`NEXT_TICK_MR` 模式下在这里真正决定是否下单** |

代码入口：`regression_t::recv`（[`regression_t.cpp`](../src/core/pricer/strategy/regression_t.cpp)）。

**要点**：因子在 `PUB_SIG` 更新，下单决策在下一个 `PUB_MKT` 做（「下一 tick 均值回归」的含义）。

### 1.3 `take_md_logic` → `prepare_take_order`（NEXT_TICK_MR）

[`regression_t_take_logic.cpp`](../src/core/pricer/strategy/regression_t_take_logic.cpp)：

**`take_md_logic`** 先做「能不能交易」的检查：

- 策略状态必须是 TRADING、在交易时段、行情正常
- 同一 tick 不能重复下单（`last_order_time` 检查）
- 把最新信号同步到 `cmpl_signal`（只有行情时间比信号新才用）

通过后调用 **`prepare_take_order`** 算：**要不要下单、买还是卖、多少手**。

**目标价 `tgt_px`（策略认为的「合理价」）**：

```
tgt_px = signal_value × ticksize + signal.mid_px
```

白话：信号说「比当时中间价偏了多少 tick」，再加回当时的中间价，得到预测价。

**四条阈值线**（单位都是价格，由 tick 换算）：

```
中间价 base_px = (买一 + 卖一) / 2
价差 spread = (卖一 - 买一) / ticksize   （多少 tick）

买入开仓线 buy_take_px   = base_px + (spread - 1 + take)     × ticksize
卖出开仓线 sell_take_px  = base_px - (spread - 1 + take)     × ticksize
买入平仓线 buy_low_take_px  = base_px + (spread - 1 + low_take) × ticksize
卖出平仓线 sell_low_take_px = base_px - (spread - 1 + low_take) × ticksize
```

`take` / `low_take` 来自 `strategy_info.conf`（smoke 示例：`take=0.8`，`low_take=0.4`）。

**决策规则（NEXT_TICK_MR）**：

| 条件 | 动作 |
|------|------|
| `tgt_px > buy_take_px` 且未超最大多头 | **买入开仓**，手数 = 还能买多少 |
| `tgt_px < sell_take_px` 且未超最大空头 | **卖出开仓（做空）** |
| 有多头且 `tgt_px < sell_low_take_px` | **平多**（卖出当前持仓） |
| 有空头且 `tgt_px > buy_low_take_px` | **平空**（买入回补） |

**`NEXT_TICK_MR_BIG_SIG`**：在上面基础上还要参考 `bigsig`（大信号方向），开仓更严、平仓更宽。

**`BAR_INTERVAL`（简述）**：走 [`regression_t_bar_interval_logic.cpp`](../src/core/pricer/strategy/regression_t_bar_interval_logic.cpp)，按 K 线时间间隔/checkpoint 交易，通常配合 `losswin_handler` 做挂单止盈止损，逻辑和 `NEXT_TICK_MR` 的「tick 抢单」不同。全链路阶段 2 的 K 线说明见 [E2E_PIPELINE.md §阶段 2](E2E_PIPELINE.md#阶段-2k-线策略侧非-signal-server)。

### 1.4 bigsig（大信号，可选）

`regression.smoke` 配置了固定阈值：`big_sig_pos=1.0`，`big_sig_neg=-1.0`。  
当 `signal_value` 超过阈值时，记录一次「大信号」方向，供 `NEXT_TICK_MR_BIG_SIG` 模式过滤假信号。

---

## 2. 下单价格怎么定

**决策阶段只比较 `tgt_px` 和阈值，不直接当下单价。** 真正发单价格在 `order_handler_t`（[`order_handler_t.cpp`](../src/core/pricer/strategy/order_handler_t.cpp)），由 **`exec_mode`** 决定：

| exec_mode | 行为 | 价格来源 |
|-----------|------|---------|
| **`LIMIT`**（smart limit） | 吃单式限价 IOC | 买：卖一 + 2×tick；卖：买一 - 2×tick |
| **`AG_LIMIT`** | 激进限价 IOC | 买：卖一（量大则 +1 tick）；卖：买一（量大则 -1 tick） |
| **`MARKET`** | 市价 IOC | 同上 +2 tick，确保成交 |
| **`GFD_LIMIT`** | 挂单直到成交或取消 | 买：买一价；卖：卖一价 |

`regression.smoke` 默认 **`GFD_LIMIT`**：在己方盘口挂单（买挂买一、卖挂卖一），属于 **make（挂单）**；前三种 IOC 属于 **take（吃单）**。

相关参数都在 `strategy_info.conf`（字段说明见 [CONFIG.md](CONFIG.md)）：

- `take` / `low_take`：开仓/平仓信号阈值（tick）
- `exec_mode`：发单方式
- `soft_alert` / `hard_alert`：接近涨跌停时暂停交易（× ticksize 换算成价格距离）

**中间价、ticksize、bid/ask** 来自实时行情 `market_data_t`；`get_mid_px` 定义在 [`utils.h`](../src/core/pricer/strategy/utils.h)。

---

## 3. 下单手数（quantity）怎么定

### 3.1 策略层：`size`（strategy_info.conf）

`regression.smoke` 里 `"size": 1` → 策略最多持 **1 手**（净仓位上限）。

在 `prepare_take_order` 里：

- 开多：`volume = max_size - 当前持仓`（例如 0 仓 → 买 1 手）
- 开空：`volume = -max_size - 当前持仓`
- 平仓：`volume = -当前持仓`（一次平完）

**NEXT_TICK_MR 不做拆单**，每个 tick 最多一笔、一次到位。

### 3.2 风控层：`risk.conf`（position_manage_t）

即使策略想下单，`trade_server_t` 还会过一层风控（[`position_manage_t.cpp`](../src/core/trade/position_manage_t.cpp)）：

- **`max_size`**：单边最大持仓（如 rb 最多 22 手）
- **`max_net_size`**：净持仓绝对值上限
- **`total_margin`**：保证金是否够用
- 还会自动判断 **开仓 / 平今 / 平昨**

`pre_place_order` 任一检查失败 → 拒单（测试里 `init_conf_zero_risk` 把 max_size 设为 0，策略有信号也发不出去）。Trade Server 行为见 [TRADE_SERVER.md](TRADE_SERVER.md)。

### 3.3 策略内持仓跟踪：position_monitor_t

`order_handler_t` 里的 `position_monitor_t`（[`position_monitor_t.cpp`](../src/core/pricer/strategy/position_monitor_t.cpp)）跟踪：

- `current_position`：已成交持仓
- `theo_position`：已发单未成交的「预期持仓」

发单前 `on_order_placed` 先加上预期量；成交/撤单后 `on_trade_done` 修正。  
`prepare_take_order` 用 `current_position + theo_position` 判断是否还能开仓。

---

## 4. 实际发单链路

```mermaid
flowchart TB
    Reg["regression_t::take_trading_logic"]
    OH1["order_handler_t\nsmart_limit / gfd_limit / ..."]
    OH2["order_handler_t::place_limit_order\nmsg PLC_ORD"]
    Ts["trade_server_t::recv"]
    Chain["strategy_manager → self_trade_checker\n→ order_manage_t → position_manage_t"]
    Td["td 交易所接口"]
    Rpt["ORD_STS 回报"]
    Result["regression_t::take_result_logic"]

    Reg --> OH1 --> OH2 --> Ts --> Chain --> Td
    Td --> Rpt --> Result
```

`order_manage_t`（[`order_manage_t.cpp`](../src/core/trade/order_manage_t.cpp)）主要维护每笔单的成交/剩余/撤单状态，**不做拆单**。

---

## 5. regression.smoke 配置摘要

文件：[`src/examples/python/strategy_info.conf`](../src/examples/python/strategy_info.conf)

| 字段 | 值 | 含义 |
|------|-----|------|
| pricer_type | NEXT_TICK_MR | tick 级均值回归 |
| size | 1 | 最多 1 手 |
| take / low_take | 0.8 / 0.4 | 开仓/平仓阈值（tick） |
| model_type | delta | 信号 = 加权因子和 |
| exec_mode | GFD_LIMIT | 挂限价单 |
| signals | 0.5 + 0.3 两个因子 | 加权系数 |

---

## 6. 数字 walkthrough（smoke 强信号买 1 手）

测试场景：[`tests/strategy/regression_smoke_test.cpp`](../tests/strategy/regression_smoke_test.cpp)，两个因子都设为 `100.0`，行情买一 `3200`、卖一 `3210`，ticksize 按生产配置 **`1`**（螺纹钢）：

**Step 1 — PUB_SIG 合成信号**

```
val = 0.5×100 + 0.3×100 = 80
signal_value = 80        （delta 模型）
mid_px = (3200+3210)/2 = 3205
```

**Step 2 — PUB_MKT 算目标价和阈值**

```
tgt_px = 80×1 + 3205 = 3285        （预测价远高于现价）

base_px = 3205
spread = (3210-3200)/1 = 10 tick
buy_take_px = 3205 + (10-1+0.8)×1 = 3214.8

3285 > 3214.8  →  触发买入开仓
volume = 1 - 0 = 1 手
```

**Step 3 — 定价发单（GFD_LIMIT）**

```
买单价格 = 买一 = 3200
发 PLC_ORD：买入 1 手 @ 3200，GFD 挂单
```

若 `risk.conf` 里 `max_size=0`（零风控测试），`position_manage_t` 会在 `trade_server` 层直接拒单，策略侧不会收到成交。

---

## 7. 一句话总结

- **因子 → 指令**：加权求和得 `signal_value` → 换算成预测价 `tgt_px` → 和 `take`/`low_take` 阈值比 → 决定买/卖/平及手数。  
- **价格**：由 `exec_mode` 从 bid/ask/tick 推导，**不是**直接用 `tgt_px`。  
- **手数**：策略 `size` 定目标仓位；`risk.conf` 的 `max_size` 等做硬限制；NEXT_TICK_MR 不拆单。  
- **发单**：`order_handler_t` 发 `PLC_ORD` → `trade_server_t` 风控链 → 交易所。

---

## 相关文档

| 主题 | 文档 |
|------|------|
| **全链路阶段 1–7** | [E2E_PIPELINE.md](E2E_PIPELINE.md) |
| **因子计算与 PUB_SIG** | [signal/README.md](../src/core/signal/README.md) |
| **因子学习问答（可选）** | [SIGNAL_LEARNING.md](SIGNAL_LEARNING.md) |
| **pricer_type 完整列表** | [pricer/strategy/README.md](../src/core/pricer/strategy/README.md) |
| **四类 JSON 配置** | [CONFIG.md](CONFIG.md) |
| **Trade Server、拒单** | [TRADE_SERVER.md](TRADE_SERVER.md) |
| **通信模型** | [SENDER_RECEPTOR.md](SENDER_RECEPTOR.md) |
| **smoke 单测** | [tests/README.md](../tests/README.md)（`[regression]` 标签） |
| **文档总索引** | [docs/README.md](README.md) |

**建议阅读顺序**：[E2E_PIPELINE.md](E2E_PIPELINE.md) → **本文** → [pricer/strategy/README.md](../src/core/pricer/strategy/README.md) → [TRADE_SERVER.md](TRADE_SERVER.md)。
