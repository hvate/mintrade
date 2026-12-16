# 因子如何变成下单指令

> **权威范围**：ploutus **策略执行层**如何把 Signal Server 算出的因子组合成交易决策，以及**下单价格**、**手数**从何而来。以默认示例 `regression.smoke`（`NEXT_TICK_MR`）为主；全链路阶段划分见 [E2E_PIPELINE.md](E2E_PIPELINE.md)。  
> **前置阅读**：因子怎么算见 [signal/README.md](../src/core/signal/README.md)；**全部 `pricer_type`** 见 [PRICER_TYPE.md](PRICER_TYPE.md)；实现文件索引见 [pricer/strategy/README.md](../src/core/pricer/strategy/README.md)。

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

实盘时 `PUB_SIG` / `PUB_MKT` / `ORD_STS` 先排进策略自己的事件队列，由策略事件线程按到达顺序处理（见 [pricer/strategy/README.md § 策略事件线程](../src/core/pricer/strategy/README.md#21-策略事件线程strategy-engine)）；下面的逻辑与线程无关。

下面以 `regression.smoke`（`NEXT_TICK_MR`）为主说明。其它 `pricer_type` 的路由与决策差异见 [PRICER_TYPE.md](PRICER_TYPE.md)。示例配置见 [`strategy_info.conf`](../config/strategy_info.conf)。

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

**要点**：因子在 `PUB_SIG` 更新，下单决策在下一个 `PUB_MKT` 做（「下一 tick 均值回归」的含义）。其它 `pricer_type` 可能在同 tick、checkpoint 或 bar 收束时决策，见 [PRICER_TYPE.md](PRICER_TYPE.md)。

### 1.3 `take_md_logic` → `prepare_take_order`（NEXT_TICK_MR）

[`modes/take_mode_t.cpp`](../src/core/pricer/strategy/modes/take_mode_t.cpp)：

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
| `tgt_px < sell_low_take_px`，且持仓加在途为多 | 在途买单撤掉；**有多头才平多**（卖出当前持仓，已在途的卖单扣减）。空仓或持空时只撤单，不买 |
| `tgt_px > buy_low_take_px`，且持仓加在途为空 | 在途卖单撤掉；**有空头才平空**（买入回补，已在途的买单扣减）。空仓或持多时只撤单，不卖 |

无论哪条规则，发单前还要按最坏情况收一次量：已有的同向在途单（含撤单中、还没回报的）全部成交后再加上这笔，持仓不能超过 `size`，超出部分这个 tick 不下（日志 `[take] volume X capped to Y`）。

**`NEXT_TICK_MR_BIG_SIG`**：在上面基础上还要参考 `bigsig`（大信号方向），开仓更严、平仓更宽。详见 [PRICER_TYPE.md §3.3](PRICER_TYPE.md#33-next_tick_mr_big_sig)。

### 1.4 bigsig（大信号，可选）

`regression.smoke` 配置了固定阈值：`big_sig_pos=1.0`，`big_sig_neg=-1.0`。  
当 `signal_value` 超过阈值时，记录一次「大信号」方向，供 `NEXT_TICK_MR_BIG_SIG` 等模式过滤或触发。使用 bigsig 的类型见 [PRICER_TYPE.md](PRICER_TYPE.md)。

---

## 2. 下单价格怎么定

**决策阶段只比较 `tgt_px` 和阈值，不直接当下单价。** 真正发单价格在 `order_handler_t`（[`order_handler_t.cpp`](../src/core/pricer/strategy/order_handler_t.cpp)），由 **`exec_mode`**（[`strategy_info.conf`](../config/strategy_info.conf) 字段，枚举见 [`regression_stat_t.h`](../src/core/pricer/strategy/regression_stat_t.h)）决定。

### 2.1 策略执行模式，不是柜台「订单类型」菜单

`exec_mode` 是 **ploutus 策略层** 的发单方式，控制 `regression_t::take_trading_logic`（[`modes/take_mode_t.cpp`](../src/core/pricer/strategy/modes/take_mode_t.cpp)）调用 `order_handler_t` 的哪条分支。**四种模式最终都走 `place_limit_order()`**，区别在 **`time_condition`（IOC / GFD）** 和 **定价规则**，并非交易所原生「市价单 / 限价单」菜单名称。

路由关系：

| exec_mode | order_handler 方法 | time_condition |
|-----------|---------------------|----------------|
| `LIMIT` | `smart_limit_order` | IOC |
| `AG_LIMIT` | `aggressive_limit_order` | IOC |
| `MARKET` | `smart_market_order` | IOC |
| `GFD_LIMIT` | `gfd_limit_order` | GFD |

### 2.2 四种 exec_mode 对比

| exec_mode | 时效 | 风格 | 定价（买 / 卖） | 说明 |
|-----------|------|------|-----------------|------|
| **`LIMIT`** | IOC | take（吃单） | 卖一 + 2 tick / 买一 − 2 tick | `_pick_price()` 穿透价，未成交部分当 tick 结束撤掉 |
| **`AG_LIMIT`** | IOC | take（吃单） | 卖一 / 买一（见下） | 贴对手价；量大时再多穿 1 tick |
| **`MARKET`** | IOC | take（吃单） | 卖一 + 2 tick / 买一 − 2 tick | **与 `LIMIT` 共用 `_pick_price()`**，并非交易所原生市价单 |
| **`GFD_LIMIT`** | GFD | make（挂单） | 买一 / 卖一 | 被动挂单直至成交或撤单 |

**定价细节（代码）**：

- **`LIMIT` / `MARKET`**：共用 `_pick_price()`——买 `ask[0] + 2×ticksize`，卖 `bid[0] − 2×ticksize`（注释：IOC 限价穿透价）。两者仅日志 tag 不同（`smart_limit_order` vs `smart_market_order`），**当前实现价格完全一致**。
- **`AG_LIMIT`**：默认买 `ask[0]`、卖 `bid[0]`；当 `abs(volume)` 大于对手档量 **或** 大于启发式 `(av×av)/bv`（买）/ `(bv×bv)/av`（卖）时，买价 +1 tick、卖价 −1 tick，便于大单穿透。
- **`GFD_LIMIT`**：买挂 `bid[0]`，卖挂 `ask[0]`，在己方盘口排队。
- **涨跌停**：以上各路最后都经 `place_limit_order`，按行情里的当日涨跌停截价——买价不高于涨停、卖价不低于跌停（贴近涨跌停时 `_pick_price()` 会越界，截到界上仍按原方向尽量成交）；另一侧越界的不动，由 Ts 拒。涨跌停和上次发给 Ts 的不同时先发 `PRC_LMT`。

### 2.3 与 take 决策的交互差异

除定价外，`exec_mode` 还影响 **`take_md_logic` 是否在挂单未了结时继续算信号**（[`modes/take_mode_t.cpp`](../src/core/pricer/strategy/modes/take_mode_t.cpp)）：

| exec_mode | `theo_position ≠ 0` 时 | 换向 / 平仓 |
|-----------|------------------------|-------------|
| `LIMIT` / `AG_LIMIT` / `MARKET` | **跳过** take 逻辑，等 IOC 回报结束 | IOC 当 tick 内了结，`theo_position` 应很快归零 |
| `GFD_LIMIT` | **继续** take 逻辑，允许场上有未成交挂单 | `prepare_take_order` 输出 `cancel ≠ 0`（方向与 `theo_position` 相反）时，`take_trading_logic` 先 **`cancel_all_orders()`** 再挂新单 |

`theo_position` 由 `position_monitor_t` 维护（见 §3.3）：发单即计入预期持仓，成交/撤单后修正。它是买卖在途量的**代数和**，买单和卖单会相互抵掉，所以不能单凭它判断还能下多少：`take_trading_logic` 另按 `order_handler_t::open_buy_volume()` / `open_sell_volume()`（挂单表剩余量 + 已发出未回报的量）收紧下单量。

Ts 收单后异步处理，策略在第一条回报（通常是 ACCEPT）到达前不知道单号，这类单不在挂单表里。`cancel_all_orders()` 撤不到它们时会逐张记下来，等它们的第一条回报一到就补撤（日志 `was asked to cancel before it was confirmed, cancel now`）；在 `cancel_all_orders()` 之后才发出的单不受影响。

第一条回报靠 `logical_id` 认出是哪张单：`order_handler_t` 发单时给每张单取一个本 handler 内唯一的号（从 1 递增），Ts 在每条回报里原样带回（本地风控拒单也带，柜台回报不带时由 Ts 按下单请求补上）。不能按回报先后对：Ts 本地拒单不等柜台，后发单的拒单会越过先发单的柜台确认先到。回报不带 `logical_id`（发单方没回传）时退回按发单先后认领，WARN `report without logical_id` 只打一次。止盈止损（`losswin_handler_t`）登记 bracket 时也用同一个号绑定第一条回报；没发出去的单（关停、重启认领未完成、柜台未登录）当场从待绑定表里删掉。

### 2.4 怎么选 exec_mode（简要）

| 场景 | 建议 |
|------|------|
| 示例 / 低冲击、愿意排队 | **`GFD_LIMIT`**（`regression.smoke` 默认） |
| 信号触发后要尽快成交、可接受略穿价 | **`LIMIT`** 或 **`MARKET`**（二者现价相同，任选其一） |
| 贴对手价吃单、大单需多穿 1 tick | **`AG_LIMIT`** |
| 需要交易所原生市价单语义 | **当前代码不支持**；`MARKET` 仍是 IOC 限价 |

相关参数都在 `strategy_info.conf`（字段说明见 [CONFIG.md § strategy_info.conf](CONFIG.md#strategy_infoconf)）：

- `take` / `low_take`：开仓/平仓信号阈值（tick）
- `exec_mode`：上述四种之一（`GFD_LIMIT`、`LIMIT`、`AG_LIMIT`、`MARKET`）
- `soft_alert` / `hard_alert`：接近涨跌停时暂停交易（× ticksize 换算成价格距离）

**中间价、ticksize、bid/ask** 来自实时行情 `market_data_t`；`get_mid_px` 定义在 [`utils.h`](../src/core/pricer/strategy/utils.h)。

> **注意**：`exec_mode` 主要作用于 **take 系**（`NEXT_TICK_MR`、`SAME_TICK_TAKER` 等）的 `take_trading_logic`。SWING、TOP、BAR_*、VOLUME_* 等类型在各自 `*_logic.cpp` 中直接调用 `smart_market_order` / `place_limit_order` / `losswin_handler`，见 [PRICER_TYPE.md](PRICER_TYPE.md) 各节。

---

## 3. 下单手数（quantity）怎么定

### 3.1 策略层：`size`（strategy_info.conf）

`regression.smoke` 里 `"size": 1` → 策略最多持 **1 手**（净仓位上限）。

在 `prepare_take_order` 里：

- 开多：`volume = max_size - 当前持仓`（例如 0 仓 → 买 1 手）
- 开空：`volume = -max_size - 当前持仓`
- 平仓：`volume = -当前持仓`（一次平完）

**NEXT_TICK_MR 不做拆单**，每个 tick 最多一笔、一次到位。

### 3.2 风控层：`risk.conf`（`order_ledger_t` + `rule_chain_t`）

即使策略想下单，`trade_server_t` 还会过一层规则链（[`order_rules_t.cpp`](../src/core/trade/risk/order_rules_t.cpp)，配置快照来自 [`order_ledger_t.cpp`](../src/core/trade/ledger/order_ledger_t.cpp)）：

- **`price_limit_rule_t`**：涨跌停校验；涨跌停来自行情（`order_handler_t` 发单前发现变化就发 `PRC_LMT`），行情没给时用 symbol 配置的 `max_price` / `min_price`
- **`direction_rule_t`**：开仓 / 平今 / 平昨方向校验；开仓单遇反向持仓按 `close_order` 先平，平不完整笔时拆成平仓段 + 开仓段（[反手拆单](TRADE_SERVER.md#开平方向与反手拆单)）
- **`max_size_rule_t`**：`max_size` 单边持仓（如 rb 最多 22 手，拆单只算开仓段）与 `max_net_size` 净持仓上限
- **`margin_rule_t`**：`total_margin` / `margin` 保证金是否够用
- **`self_trade_rule_t`**：按合约做自成交检查

任一规则失败 → `REJECT` + `done`（测试里 `init_conf_zero_risk` 把 max_size 设为 0，策略有信号也发不出去）。Ts 准入在唯一工作线程上一次做完：`view() → rules_.check() → place() → router_->add()`。Trade Server 行为见 [TRADE_SERVER.md](TRADE_SERVER.md)。

### 3.3 策略内持仓跟踪：position_monitor_t

`order_handler_t` 里的 `position_monitor_t`（[`position_monitor_t.cpp`](../src/core/pricer/strategy/position_monitor_t.cpp)）跟踪：

- `current_position`：已成交持仓
- `theo_position`：已发单未成交的「预期持仓」

发单前 `on_order_placed` 先加上预期量；成交/撤单后 `on_trade_done` 修正。

`prepare_take_order` 用 `current_position + theo_position` 判断是否还能开仓。

**策略账是本地权威**：只按 `PLC_ORD` / `ORD_STS` 增量维护，不向 Ts 查询仓位。

---

## 4. 实际发单链路

```mermaid
flowchart TB
    Reg["regression_t::take_trading_logic"]
    OH1["order_handler_t\nsmart_limit / gfd_limit / ..."]
    OH2["order_handler_t::place_limit_order\nmsg PLC_ORD"]
    Ts["trade_server_t::send"]
    Chain["rule_chain_t\nprice_limit → direction → max_size\n→ margin → self_trade"]
    Ledger["order_ledger_t + order_router_t"]
    Td["td 交易所接口"]
    Rpt["ORD_STS 回报"]
    Result["regression_t → mode_->on_result"]

    Reg --> OH1 --> OH2 --> Ts
    Ts --> Chain --> Ledger --> Td
    Td --> Rpt --> Result
```

`order_ledger_t`（[`order_ledger_t.cpp`](../src/core/trade/ledger/order_ledger_t.cpp)）是 Ts 唯一权威账本，维护在途量、合约持仓与策略持仓；`order_router_t` 维护 `local_id → 回报 receptor` 映射并在 `done()` 后清理。两者都**不做拆单**。

---

## 5. regression.smoke 配置摘要

文件：[`config/strategy_info.conf`](../config/strategy_info.conf)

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

若 `risk.conf` 里 `max_size=0`（零风控测试），`max_size_rule_t` 会在 Ts 层直接拒单，策略侧不会收到成交。

---

## 7. 一句话总结

- **因子 → 指令**：加权求和得 `signal_value` → 换算成预测价 `tgt_px` → 和 `take`/`low_take` 阈值比 → 决定买/卖/平及手数。  
- **价格**：由 `exec_mode` 从 bid/ask/tick 推导，**不是**直接用 `tgt_px`。  
- **手数**：策略 `size` 定目标仓位；`risk.conf` 的 `max_size` 等做硬限制；NEXT_TICK_MR 不拆单。  
- **发单**：`order_handler_t` 发 `PLC_ORD` → `trade_server_t` 规则链 + 账本 → 交易所。

---

## 相关文档

| 主题 | 文档 |
|------|------|
| **全链路阶段 1–7** | [E2E_PIPELINE.md](E2E_PIPELINE.md) |
| **因子计算与 PUB_SIG** | [signal/README.md](../src/core/signal/README.md) |
| **因子学习问答（可选）** | [SIGNAL_LEARNING.md](SIGNAL_LEARNING.md) |
| **全部 pricer_type 决策与配置** | [PRICER_TYPE.md](PRICER_TYPE.md) |
| **pricer_type 实现文件索引** | [pricer/strategy/README.md](../src/core/pricer/strategy/README.md) |
| **四类 JSON 配置** | [CONFIG.md](CONFIG.md) |
| **Trade Server、拒单** | [TRADE_SERVER.md](TRADE_SERVER.md) |
| **通信模型** | [SENDER_RECEPTOR.md](SENDER_RECEPTOR.md) |
| **smoke 单测** | [tests/README.md](../tests/README.md)（`[regression]` 标签） |
| **文档总索引** | [docs/README.md](README.md) |

**建议阅读顺序**：[E2E_PIPELINE.md](E2E_PIPELINE.md) → **本文（smoke 示例 + exec_mode）** → [PRICER_TYPE.md](PRICER_TYPE.md) → [TRADE_SERVER.md](TRADE_SERVER.md).
