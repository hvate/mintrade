# Trade Server（`trade_server_t` / `mkt.Ts`）

> **权威范围**：Trade Server 下单/撤单链、`local_id` 映射、风控与查询。全链路阶段见 [E2E_PIPELINE.md](E2E_PIPELINE.md)；因子→发单细节见 [SIGNAL_TO_ORDER.md](SIGNAL_TO_ORDER.md)。

**Trade Server（Ts）** 是策略与 **Trader（Td）** 之间的中间层：分配策略 **local_id**、执行风控规则链、维护唯一账本、路由回报、转发查询。C++：[`trade_server_t.cpp`](../src/core/trade/trade_server_t.cpp)；Python：`mkt.Ts(td)`。

---

## 在链路中的位置

```mermaid
flowchart LR
    Strat["Strategy / PricerX\nregression_t"]
    Ts["trade_server_t\nmkt.Ts"]
    Td["td_exchange_t\nmkt.Td / TdRander"]
    Strat -->|"PLC_ORD / ABT_ORD"| Ts
    Ts -->|"PLC_ORD / ABT_ORD / QUE_ORD"| Td
    Td -->|"ORD_STS / POS_STS / CUSCAP_STS"| Ts
    Ts -->|"ORD_STS"| Strat
```

---

## 内部组件

当前 Ts 由三块构成（旧的 `sm → pm → sc → om` 装饰器链已删除，文件仍在磁盘但不参与编译）：

| 组件 | 文件 | 职责 |
|------|------|------|
| `rule_chain_t` | `order_rules_t.*` | 准入规则链：价格限制 → 手数上限 → 开平方向 → 保证金 → 自成交 |
| `order_ledger_t` | `order_ledger_t.*` | **唯一权威账本**：在途单、总仓/保证金、按 owner 的策略持仓、id 双向映射 |
| `order_router_t` | `order_router_t.*` | `local_id → receptor` 回报路由（weak_ptr 表 + 锁外回调） |

构造（`new_trade_server`）按上述顺序注册 5 条规则。`allow_close_today` 传入账本，决定平今是否计入可用持仓。

一次下单的原子边界（整段在同一把递归锁内）：

```
ledger_->view(contract) → rules_.check(context)
  → ledger_->place(id, decision, ...) → router_->add(id, receptor)
  → td_->send(msg, shared_from_this())
```

风控拒单不进账本、不登记 receptor、不转发 Td，策略立即收到 `ORD_STS/REJECT`。

---

## `send`：策略 → Ts → Td

所有 public 入口持同一把 `std::recursive_mutex`，覆盖完整业务原子边界（见 §线程与并发）。

| 入站 `msg_t` | 行为 |
|--------------|------|
| **`PLC_ORD`** | 用当前纳秒时间戳分配 **策略 local_id**；过规则链，通过后 `ledger_->place` + `router_->add`，再转发 Td；拒单则本地 `ORD_STS`（`REJECT`/`done`）回策略 |
| **`BAT_PLC_ORD`** | 批量：每笔 `now+i` 为 local_id；逐笔独立风控，拒单单独回报；通过的单合并后转发 Td。**注意**：FTDC/CTP 默认不真正批量插入（仅 WIND；`do_batch_place_order_action` 空实现） |
| **`ABT_ORD`** | 将策略 `local_id` **反查**为 Td local_id（`ledger_->rget`）后转发；无映射则本地 `REJECT` |
| **`EXT_ABT`** | 按 `exchange_id` 外部撤单；**不**查映射表，原样转发 Td；**`receptor` 透传**（调用方 receptor，非 Ts）。未知交易所单号时 Td 记入 `ext2receptor_`，回报可**绕过** Ts |
| **`QUE_ORD`** | 查询请求 **透传** Td（`QueryDumper`、手工查询） |

日志前缀：`[trade_server]`。

---

## `recv`：Td → Ts → 策略

| 入站 `msg_t` | 行为 |
|--------------|------|
| **`ORD_STS`** | `status==NEW`：从 `pending_stack_` 取策略 id 并 `ledger_->map_id` 绑定，**不**上报策略；其它状态：`ledger_->translate` 取策略 id，改写 id 后 `ledger_->apply`，再 `router_->route` 回策略；`done==true` 后 `ledger_->clean` |
| **`POS_STS`** | `succeed=true`：置 `query_pos_` 占槽后 `ledger_->on_position`（**conf 已灌仓则跳过**）；若 `init_query_awaiting_capital_` 则链式发 CUSTOMERCAPITAL。`succeed=false` **不占槽**（可重试）；已占槽后的重复成功回报忽略 |
| **`CUSCAP_STS`** | `succeed=true`：置 `query_cap_` 后 `ledger_->on_capital`（**`total_margin>0` 时 conf 为准，跳过覆盖**）；`succeed=false` **不占槽**；已占槽后重复忽略 |
| 其它 | `unexpected msg` 警告 |

`avg_filled_px`：Td 回报常为 0，Ts 合并时 **保留** 策略侧已有均价。

---

## local_id 映射（要点）

1. 策略发 `PLC_ORD` 时，Ts 分配 **策略 local_id**（纳秒时间戳），入 `pending_stack_`。
2. Td 回报 `ORD_STS` 且 `status=NEW` 时，从栈上取策略 id，与 Td 的 `local_id` **绑定**（`map_id`）。
3. 后续 ACCEPT/FILLED/… 用 Td id 查表，改写为 **策略 id** 再回调策略。
4. 策略撤单 `ABT_ORD` 带 **策略 id**；Ts 转为 Td id 再发柜台。

单测覆盖：[`tests/trade/trade_server_test.cpp`](../tests/trade/trade_server_test.cpp) — `./ut "[trade_server]"`。

---

## 启动查询 `init_query`

真实 Td 构造 `mkt.Ts(td)` 时 Python **自动**调用 `trade_server_init_query()`（**`TdRander` 跳过**）：

1. `init_query()` 重置 `query_pos_`/`query_cap_`，置 `init_query_awaiting_capital_`，发 `QUE_ORD` kind=`POSITION`
2. Td 回报 `POS_STS` → Ts `recv`：首次有效时若查询成功则 `ledger_->on_position`（**conf 已灌仓则跳过叠加**）；若 flag 仍为 true 则清 flag 并链式发 `QUE_ORD` kind=`CUSTOMERCAPITAL`
3. Td 回报 `CUSCAP_STS` → `ledger_->on_capital`（**`total_margin>0` 时 conf 为准**）

回报驱动串行，**无固定 sleep**。POS_STS 失败（`succeed=false`）仍链式发资金查询，但不调用 `on_position`，且**不占槽**（可重试）。各类型在**成功应用后**占槽；重复成功回报忽略。`reload_position()` 与再次 `init_query()` 重置占槽 flag。仿真 Td 通常无查询响应。

柜台支持见 [VENDOR_SDK.md § 查询](VENDOR_SDK.md#查询query_t与持仓--资金)。

手动：

```python
from ploutus import mkt
ts = mkt.Ts(td)
ts.reload_config()      # 重读 risk.conf
ts.reload_position()    # 重读 risk 中持仓字段
ts.log_position("rb1705")
ts.reset_margin(0)
```

---

## Python API（`mkt.Ts`）

| 方法 | C++ | 说明 |
|------|-----|------|
| `Ts(td, allow_close_today=True)` | `new_trade_server` + 可选 `init_query` | `td` 须为 `Td` / `SimTd` / `TdRander` 等 `Market` 子类 |
| `reload_config()` | `reload_config()` | 重载 `risk.conf` |
| `reload_position()` | `reload_position()` | 重载 risk 持仓 map |
| `log_position(contract)` | `print_positions` | 日志打印持仓 |
| `reset_margin(diff)` | `reset_margin` | 调整保证金预算（正数增加、负数减少） |

> 说明：`register_strategy` / `close_position` / `strategy_position` / `strategy_inflight_volume` 已于 2026-12-04 移除。策略账由策略本地 `position_monitor_t` 独立维护，不回头查询 Ts；一键平仓接口已撤销。

---

## 按单 receptor 路由

Ts **没有**按策略名的 receptor 名表——唯一路由机制是 `send(msg, receptor)`：

- `PLC_ORD` / `BAT_PLC_ORD` 在风控通过之后、`td_->send` 之前调用 `router_->add(id, receptor)`；拒单路径不登记 receptor。
- 后续所有 `ORD_STS` 按 `local_id` 查 `router_`，回到同一个 receptor。
- 路由表用 `weak_ptr` 持有 receptor，避免循环引用；`done` 回报后自动 erase。

单测：`trade_server_test.cpp` — `trade_server routes every order result to the send receptor`。

---

## 线程与并发

`trade_server_t` **外部并发安全**：所有 public 入口（`send` / `recv` / `close` 类配置接口 / 查询接口）在函数首行持同一把 `std::recursive_mutex`，覆盖完整业务原子边界。

### 设计模型

| 方向 | 调用方 | 说明 |
|------|--------|------|
| 上行 | 策略 `send(PLC_ORD / ABT_ORD / …)` | 发单、撤单、查询 |
| 下行 | Td `recv(ORD_STS / POS_STS / …)` | 柜台回报进入 Ts，再路由至策略 receptor |

实盘中这两条路径来自**不同线程**：策略线程调 `send`，FTDC/CTP 的 API 回调线程调 `recv`。递归锁保证 `view → rules.check → ledger.place → router.add` 与 `ledger.apply → router.route` 各自原子，杜绝 TOCTOU 超仓。

### 为什么用递归锁

- 同线程重入：`td_->send()` 在 FTDC 里会**同步回调** `ts->recv(NEW)`；回测 Td（`td_rander` 三次回调、self_trader）也同步回调。`recursive_mutex` 承接这些重入，不死锁。
- 跨线程：API 回报线程阻塞等待正在进行的 `send()` 释放锁，串行化而非丢单。
- 锁序单向：`Ts.mutex_ → FTDC.plc_mutex_`（`plc_mutex_` 只在 `send` 的 PLC/BAT 分支获取，而它只由已持 Ts 锁的 `Ts::send()` 发起），无 ABBA 风险。`cmd_cv_` 的等待只在登录阶段，不在下单/回报链路上。

### 代价与演进

持锁期间会调用 `td_->send()` 与 `receptor->recv()`——即**临界区内做外部 IO**。正确性优先，但慢柜台回调会阻塞其他入口。若将来需要更高并发，方向是把 Ts 改成 Actor（单写者队列 + 状态操作与外部 IO 分离），属于独立架构升级，当前单账户量级无此必要。

文档与头文件注释见 [`trade_server_t.h`](../src/core/trade/trade_server_t.h) 文件头与类注释。

---

## 与 `prc.Strategy` 组装

```python
import ploutus_env
ploutus_env.setup()
from ploutus import mkt, prc, conf, log

conf.add("signal", ploutus_env.config_path("signals.conf"))
conf.add("symbol", ploutus_env.config_path("symbol_list.conf"))
conf.add("strategy", ploutus_env.config_path("strategy_info.conf"))
conf.add("risk", ploutus_env.config_path("risk.conf"))

td = mkt.TdRander()                    # 或 mkt.Td(..., type=mkt.Td.CTP)
md = mkt.MdReplayer([ploutus_env.replay_file()])
ts = mkt.Ts(td)
ss = mkt.Ss(md, multithread=False)
strat = prc.Strategy("regression.smoke", "20161111", ts, ss)
strat.start()
md.run()
```

配置字段见 [CONFIG.md](CONFIG.md)。回放 + 因子见 [BACKTEST.md](BACKTEST.md)。

---

## 常见拒单原因（风控）

规则链任一规则失败即拒单，策略收到统一 `status=REJECT` / `done=true` / `reason!=NO_ERROR`，不转发柜台。规则顺序与常见原因：

| 规则 | reason | 检查 |
|------|--------|------|
| `price_limit_rule_t` | `EXCEED_PRICE_LIMIT` | 限价超出 `symbol_list.conf` 的 `max_price`/`min_price`；运行时可用 `update_price_limits(contract, max, min)` 覆盖 |
| `max_size_rule_t` | `EXCEED_MAX_POS` | `max_size` / `default_max_size`、`max_net_size` 配置 |
| `direction_rule_t` | `EXCEED_MAX_POS` | 开平方向与持仓不匹配 |
| `margin_rule_t` | `EXCEED_MARGIN` | `total_margin`（总预算）、`margin` map |
| `self_trade_rule_t` | `EXCEED_MAX_POS` | 自成交检查 |

详见 [CONFIG.md](CONFIG.md) 与 [TROUBLESHOOTING.md](TROUBLESHOOTING.md)。

---

## `self_trader_t` 与 Ts 边界

[`self_trader_t`](../src/core/trade/self_trader_t.cpp) 用于自成交压测/探针，**不**走 Ts 完整风控链：

| 阶段 | 行为 |
|------|------|
| 本地 waiting | `PLC_ORD` 在 `self_trader_t` 内合成 `ORD_STS/NEW`，**不**调用 `ts_->send` |
| 转发 Ts | `place_order_no_lock` → `ts_->send(PLC_ORD)`，经 Ts 规则链 |
| 撤单 | waiting 单本地 cancel；已映射 Ts id 时 `ABT_ORD` 用 Ts local_id 转发；未知 id → `REJECT`+`done` |

自成交规则仍作用于**经 Ts 转发**的挂单；本地 waiting 占位由 `self_trader_t` 自行维护。单测：`[selftrade]`（[`self_trader_test.cpp`](../tests/trade/self_trader_test.cpp)）。

---

## 未实现 / 规划

| 项 | 说明 |
|----|------|
| **`SUB_STR` / `ACK_STR`** | [`msg_t.h`](../src/core/protobuf/msg_t.h) 已预留 `0x300x`，Ts **未**实现字符串通道 |
| **FIX `broker_t`** | 并行 WIP 路径，默认构建未编入 `ploutus_core` |
| **Actor 化单写者队列** | 若未来需临界区外做 IO，见 §线程与并发「代价与演进」 |

---

## 相关文档

| 主题 | 文档 |
|------|------|
| **因子 → 发单细节** | [SIGNAL_TO_ORDER.md](SIGNAL_TO_ORDER.md) |
| **全链路阶段 5–6** | [E2E_PIPELINE.md](E2E_PIPELINE.md) |
| **Protobuf 消息** | [PROTOBUF.md](PROTOBUF.md) |
| **风控配置** | [CONFIG.md](CONFIG.md) |
| **策略发单** | [pricer/strategy/README.md](../src/core/pricer/strategy/README.md) |
| **单测** | [tests/README.md](../tests/README.md) |
| **示例** | [src/examples/README.md](../src/examples/README.md) |
| **排错（拒单）** | [TROUBLESHOOTING.md](TROUBLESHOOTING.md) |
| **文档总索引** | [docs/README.md](README.md) |
