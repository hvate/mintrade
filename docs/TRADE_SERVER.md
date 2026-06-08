# Trade Server（`trade_server_t` / `mkt.Ts`）

> **权威范围**：Trade Server 下单/撤单链、`local_id` 映射、风控与查询。全链路阶段见 [E2E_PIPELINE.md](E2E_PIPELINE.md)；因子→发单细节见 [SIGNAL_TO_ORDER.md](SIGNAL_TO_ORDER.md)。

**Trade Server（Ts）** 是策略与 **Td** 之间的中间层：分配策略 **local_id**、风控链、回报 id 映射、查询转发。C++：[`trade_server_t.cpp`](../src/core/trade/trade_server_t.cpp)；Python：`mkt.Ts(td)`。全链路阶段 5–7 概览见 [E2E_PIPELINE.md](E2E_PIPELINE.md)；因子→发单见 [SIGNAL_TO_ORDER.md](SIGNAL_TO_ORDER.md)。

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

策略 **不直接** 对 Td 发单（除非 bypass，如 `PricerX` 直连 Td）；经 Ts 的路径统一走 `position_manage_t` + `order_manage_t` + `self_trade_checker_t`。

---

## 内部组件

| 组件 | 职责 |
|------|------|
| `position_manage_t` | 读 `risk.conf`；保证金、max_size / max_net_size、持仓 |
| `order_manage_t` | 报单合法性、与持仓联动 |
| `self_trade_checker_t` | 自成交检查 |
| `strategy_manager_t` | 聚合上述模块，处理 `place_order` / `on_result` |
| `idmap_` / `ridmap_` | **Td local_id ↔ 策略 local_id** 双向映射 |

构造：`trade_server_t::new_trade_server(td, allow_close_today)`；`allow_close_today` 传入 `position_manage_t`（平今规则）。

---

## `send`：策略 → Ts → Td

| 入站 `msg_t` | 行为 |
|--------------|------|
| **`PLC_ORD`** | 用当前时间戳分配 **策略 local_id**（`_id`）；`sm_->place_order` 风控；通过则 **原样转发** Td；拒单则立刻 `ORD_STS` 给策略（不转发） |
| **`BAT_PLC_ORD`** | 批量下单；为每笔分配 `now+i` 为 local_id；风控失败的单单独回报；接受的单合并后转发 Td |
| **`ABT_ORD`** | 将策略 `local_id` **反查** 为 Td local_id（`rget_id`）后转发 |
| **`EXT_ABT`** | 按 exchange_id 外部撤单，**不**做 id 映射，直接转发 |
| **`QUE_ORD`** | 查询请求 **透传** Td（`QueryDumper`、手工查询） |

日志前缀：`[trade_server]`，含 `local_id`、`contract`、拒单 `reason` 等（见源码 `logger_t::info/warn`）。

---

## `recv`：Td → Ts → 策略

| 入站 `msg_t` | 行为 |
|--------------|------|
| **`ORD_STS`** | `status==NEW`：建立 **Td id → 策略 id** 映射后 **不** 上报策略；其它状态：映射为策略 id，`sm_->on_result`；`done==true` 时清理映射与缓存 |
| **`POS_STS`** | **仅首次** 有效：`sm_->on_position`；重复 **忽略** |
| **`CUSCAP_STS`** | **仅首次** 有效：`sm_->on_capital`；重复 **忽略** |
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

1. `QUE_ORD` kind=`POSITION` → sleep 1s  
2. `QUE_ORD` kind=`CUSTOMERCAPITAL`

Ts 作为 Td 的 receptor 收 `POS_STS` / `CUSCAP_STS`，灌入 `strategy_manager_t`。**仅处理各类型第一次**；仿真 Td 通常无查询响应。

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

经 `sm_->place_order` 失败时，策略立即收到 `ORD_STS`（`done=true`，`reason!=NO_ERROR`）。常见与 **`risk.conf`** 相关：

| 现象 | 检查 |
|------|------|
| `EXCEED_MAX_POS` | `max_size` / `default_max_size` 为 0 或未配置 port |
| 保证金不足 | `total_margin`、`margin` map |
| 自成交 | `self_trade_checker_t` |

详见 [CONFIG.md](CONFIG.md) 与 [TROUBLESHOOTING.md](TROUBLESHOOTING.md)。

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
