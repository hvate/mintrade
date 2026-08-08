# Trade Server（`trade_server_t` / `mkt.Ts`）

> **权威范围**：Trade Server 下单/撤单链、`local_id` 映射、风控与查询。全链路阶段见 [E2E_PIPELINE.md](E2E_PIPELINE.md)；因子→发单细节见 [SIGNAL_TO_ORDER.md](SIGNAL_TO_ORDER.md)。

**Trade Server（Ts）** 是策略与 **Trader（Td）** 之间的中间层：分配策略 **local_id**、风控链、回报 id 映射、查询转发。C++：[`trade_server_t.cpp`](../src/core/trade/trade_server_t.cpp)；Python：`mkt.Ts(td)`。全链路阶段 5–7 概览见 [E2E_PIPELINE.md](E2E_PIPELINE.md)；因子→发单见 [SIGNAL_TO_ORDER.md](SIGNAL_TO_ORDER.md)。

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

策略 **不直接** 对 Td 发单（除非 bypass，如 `PricerX` 直连 Td）；经 Ts 的路径走装饰器链（见下）。

---

## 内部组件

| 组件 | 职责 |
|------|------|
| `strategy_manager_t` | 链首：`place_order` / `on_result`；`local_id → receptor` 回报路由 |
| `position_manager_t` | 涨跌停、保证金、max_size / max_net_size、开平方向、持仓账本 |
| `self_trade_checker_t` | 自成交占位 / 检查 |
| `order_manager_t` | 链尾：在途单 `id2state_`（成交量、均价、done） |
| `idmap_` / `ridmap_` | **Td local_id ↔ 策略 local_id** 双向映射 |

构造（`new_trade_server`）：

```
om = order_manager(nullptr)
sc = self_trade_checker(om)
pm = position_manager(allow_close_today, sc)
sm = strategy_manager(pm)
```

调用顺序（外→内）：**`sm_ → pm_ → sc_ → om_`**。`allow_close_today` 传入 `position_manager_t`（平今规则）。

---

## `send`：策略 → Ts → Td

| 入站 `msg_t` | 行为 |
|--------------|------|
| **`PLC_ORD`** | 用当前纳秒时间戳分配 **策略 local_id**；`sm_->place_order` 过风控链；通过则 `sm_->add` 后转发 Td；拒单则立刻 `ORD_STS`（`REJECT`/`done`）给策略（不转发 Td） |
| **`BAT_PLC_ORD`** | 批量：每笔 `now+i` 为 local_id；风控失败单独回报；接受的单合并后转发 Td。**注意**：FTDC/CTP 默认不真正批量插入（`msg_t.h`：仅 WIND；`do_batch_place_order_action` 空实现） |
| **`ABT_ORD`** | 将策略 `local_id` **反查** 为 Td local_id（`rget_id`）后转发；无映射则本地 `REJECT` |
| **`EXT_ABT`** | 按 `exchange_id` 外部撤单；**不**查 `idmap_`/`ridmap_`，原样转发 Td；**`receptor` 透传**（调用方 receptor，非 Ts）。未知交易所单号时 Td 记入 `ext2receptor_`，回报可**绕过** Ts |
| **`QUE_ORD`** | 查询请求 **透传** Td（`QueryDumper`、手工查询） |

日志前缀：`[trade_server]`，含 `local_id`、`contract`、拒单 `reason` 等（见源码 `logger_t::info/warn`）。

---

## `recv`：Td → Ts → 策略

| 入站 `msg_t` | 行为 |
|--------------|------|
| **`ORD_STS`** | `status==NEW`：建立 **Td id → 策略 id** 映射后 **不** 上报策略；其它状态：映射为策略 id 后 `sm_->on_result`；**GFD/IOC 含 PARTIAL 等中间态均转发**策略（`strategy_manager_t::post_on_result`）；`done==true` 时清理映射与缓存 |
| **`POS_STS`** | `succeed=true`：置 `query_pos_` 占槽后 `sm_->on_position`（**conf 已灌仓则跳过**；否则对 `bought`/`ydposition` 等 **`+=`**）；若 `init_query_awaiting_capital_` 则链式发 CUSTOMERCAPITAL。`succeed=false` **不占槽**（可重试）。已占槽后的重复成功回报 **忽略** |
| **`CUSCAP_STS`** | `succeed=true`：置 `query_cap_` 后 `sm_->on_capital`（**`total_margin>0` 时 conf 为准，跳过覆盖**）；`succeed=false` **不占槽**；已占槽后重复忽略 |
| 其它 | `unexpected msg` 警告 |

`avg_filled_px`：Td 回报常为 0，Ts 合并时 **保留** 策略侧已有均价。

---

## local_id 映射（要点）

1. 策略发 `PLC_ORD` 时，Ts 分配 **策略 local_id**（纳秒时间戳）。
2. Td 回报 `ORD_STS` 且 `status=NEW` 时，Td 的 `local_id` 与刚分配的策略 id **绑定**。
3. 后续 ACCEPT/FILLED/… 使用 Td id 查表，改写为 **策略 id** 再回调策略。
4. 策略撤单 `ABT_ORD` 带 **策略 id**；Ts 转为 Td id 再发柜台。

单测覆盖：[`tests/trade/trade_server_test.cpp`](../tests/trade/trade_server_test.cpp) — `./ut "[trade_server]"`。

---

## 启动查询 `init_query`

真实 Td 构造 `mkt.Ts(td)` 时 Python **自动**调用 `trade_server_init_query()`（**`TdRander` 跳过**）：

1. `init_query()` 重置 `query_pos_`/`query_cap_`，置 `init_query_awaiting_capital_`，发 `QUE_ORD` kind=`POSITION`
2. Td 回报 `POS_STS` → Ts `recv`：首次有效时若查询成功则 `sm_->on_position`（**conf 已灌仓则跳过叠加**，见 P0-5）；若 flag 仍为 true 则清 flag 并链式发 `QUE_ORD` kind=`CUSTOMERCAPITAL`
3. Td 回报 `CUSCAP_STS` → `sm_->on_capital`（**`total_margin>0` 时 conf 为准，不覆盖 `remain_margin`**，见 P1-3）

回报驱动串行，**无固定 sleep**。POS_STS 失败（`succeed=false`）仍链式发资金查询，但不调用 `on_position`，且**不占槽**（可重试）。各类型在**成功应用后**占槽；重复成功回报忽略。`reload_position()` 与再次 `init_query()` 重置占槽 flag，允许重查灌账。仿真 Td 通常无查询响应。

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
| `reset_margin(diff)` | `reset_margin` | 调整剩余保证金 |

策略注册（C++）：`register_strategy(name, receptor)` — 由 `prc.Strategy` / regression 内部绑定，Python 一般不直接调。

---

## 策略名表 vs 按单 receptor 路由

Ts 存在两条与策略 receptor 相关的路径，**容易混淆**：

| 机制 | 写入 | 读取 / 用途 |
|------|------|-------------|
| **名表** `register_strategy(name, receptor)` | `strat_name2strat_` | `get_strategy(name)` 按名查询 receptor；**不参与** PLC_ORD 路由 |
| **按单路由** `send(msg, receptor)` | `sm_->add(local_id, receptor)` | `recv(ORD_STS)` → `sm_->on_result` → `post_on_result` 按 **local_id** 回传 |

**ORD 路由权威**始终是 `send` 传入的 `receptor`：`PLC_ORD` / `BAT_PLC_ORD` 在 `place_order` **风控通过之后**、`td_->send` 之前调用 `sm_->add(local_id, receptor)`；拒单路径不登记 receptor。后续 ACCEPT/FILLED/… 均回到该 receptor。`register_strategy` 仅登记「策略名 → receptor」供查询或多策略注册（如 regression `new_strategy` 绑定 `order_handler_`），**不会**改写按单路由。

若已调用 `register_strategy` 且 `send` 使用的 `receptor` 与名表中任一登记项的 `shared_ptr` 均不一致，Ts 会打 **WARN**（`warn_if_unregistered_receptor`），但路由仍按 `send` 的 receptor 执行。典型误用：`register(A, receptor_a)` 却 `send(PLC_ORD, receptor_b)` — 回报到 **B**，并可能 WARN。

单测：`trade_server_test.cpp` — `register vs send receptor mismatch`。

---

## 线程与并发

`trade_server_t` **不是**线程安全的：禁止多线程并发对同一实例调用 `send` / `recv`。

### 设计模型：单 receptor 线程

典型部署中，**一条策略 receptor 线程**（或 Td 回调所在的同一线程）串行驱动 Ts：

| 方向 | 调用方 | 说明 |
|------|--------|------|
| 上行 | 策略 `send(PLC_ORD / ABT_ORD / …)` | 发单、撤单、查询 |
| 下行 | Td `recv(ORD_STS / POS_STS / …)` | 柜台回报进入 Ts，再路由至策略 receptor |

`mkt.Ts(td)` + `prc.Strategy` 回放/实盘均符合此模型：策略与 Td 回报在同一线程或 **同步回调链** 上顺序执行，而非线程池并行。

### `mutex_` 的真实用途

`trade_server_t` 持有 `std::recursive_mutex mutex_`，保护 `pending_stack_`、`idmap_`、`ridmap_`、`id2result_` 等可变状态。

该锁是为 **同线程嵌套可重入** 而设（例如 `send` 路径内同步触发 `recv`，或装饰器链内嵌套调用），**不是**为跨线程并发访问。多线程同时 `send`/`recv` 仍会导致数据竞争与未定义行为。

### `thread_local` 与 P0-1 收尾

| 项 | 说明 |
|----|------|
| **`pending_stack_`（P0-1 已修复）** | 原 `thread_local` id 映射状态已改为成员 `pending_stack_`（`pending_map_ctx_t` 栈），由 `mutex_` 保护；支持 BAT/单笔嵌套与顺序 NEW 映射。 |
| **`g_processing_volume_committed`** | `position_manager_t` 内 `thread_local bool`，标记本线程装饰器链中 `add_processing_volume` 是否已提交；`post_place_order(..., false)` 失败回滚时读取。**仅在同线程装饰器链内有效**，与 Ts 单线程模型一致。 |

### 若需多线程

当前 **不** 计划将 Ts 全面线程安全化。若未来需从多线程访问：

1. 将全部可变状态（含 `strategy_manager_t` 路由表、风控链状态）纳入统一锁或单写者队列；或
2. 在外层用 **单线程消息队列** 将 send/recv 派发到 receptor 线程（推荐，与现有 `sender_i` / `receptor_i` 模型一致）。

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

经 `sm_->place_order` 失败时，策略立即收到 `ORD_STS`（**统一 `status=REJECT`、`done=true`**，`reason!=NO_ERROR`；`position_manager_t`、`self_trade_checker_t`、`trade_server_t` 撤单拒识路径一致）。`order_handler_t` 对 `REJECT` 单独分支（`on_order_rejected` 后 `chain_recv`）。常见与 **`risk.conf`** / **`symbol_list.conf`** 相关：

| 现象 | 检查 |
|------|------|
| `EXCEED_MAX_POS` | `max_size` / `default_max_size` 为 0 或未配置 port |
| `EXCEED_PRICE_LIMIT` | `position_manager_t::check_price_limit`：限价超出 `symbol_list.conf` 中 `max_price`/`min_price`（`reload_config` 加载；二者未同时配置有效值或 `price<=0` 则跳过）；运行时可用 `update_price_limits(contract, max, min)` 覆盖 |
| 保证金不足 | `total_margin`、`margin` map；`total_margin>0` 时以 conf 为准，CUSCAP_STS 不覆盖 |
| 自成交 | `self_trade_checker_t`：GFD/IOC 均在 `pre_place_order` 占位（`add`），`post_place_order(false)` 或 `pre_on_result`（`done`）释放 |

详见 [CONFIG.md](CONFIG.md) 与 [TROUBLESHOOTING.md](TROUBLESHOOTING.md)。

---

## `self_trader_t` 与 Ts 边界

[`self_trader_t`](../src/core/trade/self_trader_t.cpp) 用于自成交压测/探针，**不**走 Ts 完整风控链：

| 阶段 | 行为 |
|------|------|
| 本地 waiting | `PLC_ORD` 在 `self_trader_t` 内合成 `ORD_STS/NEW`，**不**调用 `ts_->send` |
| 转发 Ts | `place_order_no_lock` → `ts_->send(PLC_ORD)`，经 Ts `sm_ → pm_ → sc_ → om_` |
| 撤单 | waiting 单本地 cancel；已映射 Ts id 时 `ABT_ORD` 用 Ts local_id 转发；未知 id → `REJECT`+`done` |

自成交检查器仍作用于 **经 Ts 转发** 的挂单；本地 waiting 占位由 `self_trader_t` 自行维护。单测：`[selftrade]`（[`self_trader_test.cpp`](../tests/trade/self_trader_test.cpp)）、`[strategy_manager]`（IOC PARTIAL 转发，[`order_handler_chain_test.cpp`](../tests/trade/order_handler_chain_test.cpp)）。

---

## 未实现 / 规划

| 项 | 说明 |
|----|------|
| **`SUB_STR` / `ACK_STR`** | [`msg_t.h`](../src/core/protobuf/msg_t.h) 已预留 `0x300x`，Ts **未**实现字符串通道 |
| **FIX `broker_t`** | 并行 WIP 路径，默认构建未编入 `ploutus_core` |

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
